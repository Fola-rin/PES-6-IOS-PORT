#include "PesPadMacBridge.h"
#include "input/PesPadInjection.h"

#include <QElapsedTimer>
#include <QFont>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QStatusBar>
#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
	QPointF MouseLocalPos(const QMouseEvent* event)
	{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		return event->position();
#else
		return event->localPos();
#endif
	}

	float EnvFloat(const char* name, float fallback)
	{
		const char* value = std::getenv(name);
		if(value == nullptr || value[0] == '\0')
		{
			return fallback;
		}
		char* end = nullptr;
		const float parsed = std::strtof(value, &end);
		if(end == value)
		{
			return fallback;
		}
		return parsed;
	}

	bool EnvFlag(const char* name, bool fallback)
	{
		const char* value = std::getenv(name);
		if(value == nullptr || value[0] == '\0')
		{
			return fallback;
		}
		if(value[0] == '0' || value[0] == 'f' || value[0] == 'F' || value[0] == 'n' || value[0] == 'N')
		{
			return false;
		}
		return true;
	}

	// Tunables (match configs/pes-2009.json; overridable via env).
	float StickRadiusPx()
	{
		return std::max(24.0f, EnvFloat("PES_STICK_RADIUS_PX", 96.0f));
	}

	float Deadzone()
	{
		return std::clamp(EnvFloat("PES_STICK_DEADZONE", 0.12f), 0.0f, 0.9f);
	}

	float SprintOnThreshold()
	{
		return std::clamp(EnvFloat("PES_SPRINT_ON", 0.75f), 0.05f, 1.0f);
	}

	float SprintOffThreshold()
	{
		const float on = SprintOnThreshold();
		const float off = EnvFloat("PES_SPRINT_OFF", 0.65f);
		return std::clamp(off, 0.0f, on - 0.01f);
	}

	bool DoubleTapLockEnabled()
	{
		return EnvFlag("PES_SPRINT_DOUBLE_TAP", true);
	}

	qint64 DoubleTapWindowMs()
	{
		return static_cast<qint64>(std::max(80.0f, EnvFloat("PES_SPRINT_DOUBLE_TAP_MS", 320.0f)));
	}

	qint64 FlickWindowMs()
	{
		return static_cast<qint64>(std::max(40.0f, EnvFloat("PES_FLICK_WINDOW_MS", 80.0f)));
	}

	float FlickMinPx()
	{
		return std::max(8.0f, EnvFloat("PES_FLICK_MIN_PX", 28.0f));
	}

	// --- Stick / sprint state ---
	bool g_stickDragging = false;
	QPointF g_stickOrigin;
	float g_stickX = 0.0f;
	float g_stickY = 0.0f;
	float g_stickMag = 0.0f;
	bool g_sprintAuto = false;
	bool g_sprintLocked = false;

	QElapsedTimer g_lastLeftTapClock;
	bool g_lastLeftTapValid = false;
	QPointF g_lastLeftTapPos;
	QLabel* g_stickVizLabel = nullptr;
	QLabel* g_actionVizLabel = nullptr;

	// --- Profile / contextual actions ---
	PesPadMacBridge::Profile g_profile = PesPadMacBridge::Profile::Match;
	PesPadMacBridge::ActionContext g_actionContext = PesPadMacBridge::ActionContext::Attack;

	enum class HitZone
	{
		None = 0,
		StickHalf,
		Pass,
		Through,
		Shoot,
		Cross,
		Press,
		Tackle,
		SwitchPlayer,
		KeeperRush,
		CallForPass,
		Pause,
		Menu,
		ContextToggle,
	};

	HitZone g_heldZone = HitZone::None;
	PS2::CControllerInfo::BUTTON g_heldButton = PS2::CControllerInfo::CROSS;
	bool g_heldHasButton = false;
	char g_lastActionName[48] = "-";

	// Shoot charge + flick tracking
	bool g_shootHeld = false;
	QPointF g_shootOrigin;
	QPointF g_shootLast;
	QElapsedTimer g_shootClock;
	QElapsedTimer g_shootSampleClock;

	qreal g_lastViewportW = 1280.0;
	qreal g_lastViewportH = 720.0;

	float ClampNorm(float v)
	{
		return std::clamp(v, -1.0f, 1.0f);
	}

	void SetLastAction(const char* name)
	{
		std::snprintf(g_lastActionName, sizeof(g_lastActionName), "%s", name ? name : "-");
	}

	void PublishSprint()
	{
		const bool held = g_sprintLocked || (g_stickDragging && g_sprintAuto);
		CPesPadInjection::GetInstance().SetButton(PS2::CControllerInfo::R1, held);
	}

	void UpdateSprintFromMagnitude(float mag)
	{
		if(g_sprintLocked)
		{
			PublishSprint();
			return;
		}
		if(!g_stickDragging)
		{
			g_sprintAuto = false;
			PublishSprint();
			return;
		}
		if(!g_sprintAuto && mag >= SprintOnThreshold())
		{
			g_sprintAuto = true;
		}
		else if(g_sprintAuto && mag < SprintOffThreshold())
		{
			g_sprintAuto = false;
		}
		PublishSprint();
	}

	void ApplyDeadzone(float& x, float& y, float& mag)
	{
		const float dz = Deadzone();
		mag = std::sqrt(x * x + y * y);
		if(mag <= dz || mag < 1e-6f)
		{
			x = 0.0f;
			y = 0.0f;
			mag = 0.0f;
			return;
		}
		const float scaled = (mag - dz) / (1.0f - dz);
		const float factor = scaled / mag;
		x = ClampNorm(x * factor);
		y = ClampNorm(y * factor);
		mag = std::min(1.0f, scaled);
	}

	void ApplyStickFromPoint(const QPointF& pos)
	{
		const float radius = StickRadiusPx();
		const float dx = static_cast<float>(pos.x() - g_stickOrigin.x());
		const float dy = static_cast<float>(pos.y() - g_stickOrigin.y());
		float x = ClampNorm(dx / radius);
		float y = ClampNorm(dy / radius);
		const float rawMag = std::sqrt(x * x + y * y);
		if(rawMag > 1.0f)
		{
			x /= rawMag;
			y /= rawMag;
		}

		float mag = 0.0f;
		ApplyDeadzone(x, y, mag);
		g_stickX = x;
		g_stickY = y;
		g_stickMag = mag;
		CPesPadInjection::GetInstance().SetLeftStickNorm(x, y);
		UpdateSprintFromMagnitude(mag);
	}

	void ClearStickMotion(bool clearSprintLock)
	{
		g_stickDragging = false;
		g_stickX = 0.0f;
		g_stickY = 0.0f;
		g_stickMag = 0.0f;
		g_sprintAuto = false;
		if(clearSprintLock)
		{
			g_sprintLocked = false;
		}
		CPesPadInjection::GetInstance().SetLeftStickNorm(0.0f, 0.0f);
		PublishSprint();
	}

	bool MaybeToggleSprintLock(const QPointF& pos)
	{
		if(!DoubleTapLockEnabled())
		{
			return false;
		}
		if(!g_lastLeftTapValid || !g_lastLeftTapClock.isValid())
		{
			return false;
		}
		const qint64 elapsed = g_lastLeftTapClock.elapsed();
		if(elapsed > DoubleTapWindowMs())
		{
			return false;
		}
		const float dx = static_cast<float>(pos.x() - g_lastLeftTapPos.x());
		const float dy = static_cast<float>(pos.y() - g_lastLeftTapPos.y());
		const float dist = std::sqrt(dx * dx + dy * dy);
		if(dist > 56.0f)
		{
			return false;
		}
		g_sprintLocked = !g_sprintLocked;
		PublishSprint();
		return true;
	}

	void RememberLeftTap(const QPointF& pos)
	{
		g_lastLeftTapPos = pos;
		g_lastLeftTapClock.restart();
		g_lastLeftTapValid = true;
	}

	struct ActionSlot
	{
		HitZone zone;
		const char* label;
		float nx; // 0..1 of viewport
		float ny;
		PS2::CControllerInfo::BUTTON button;
		bool hasButton;
		bool todo;
	};

	// Button radius as fraction of min(viewport W,H).
	float ActionRadiusNorm()
	{
		return std::clamp(EnvFloat("PES_ACTION_RADIUS", 0.055f), 0.03f, 0.12f);
	}

	void BuildActionSlots(ActionSlot* out, int& count)
	{
		count = 0;
		const bool bal = g_profile == PesPadMacBridge::Profile::BaL;
		// BaL vertical camera: keep cluster lower-right / edges so center pitch stays clear.
		const float cx = bal ? 0.84f : 0.78f;
		const float cy = bal ? 0.72f : 0.55f;
		const float dx = bal ? 0.10f : 0.12f;
		const float dy = bal ? 0.12f : 0.15f;

		auto push = [&](HitZone z, const char* label, float x, float y, PS2::CControllerInfo::BUTTON b, bool has, bool todo) {
			out[count++] = ActionSlot{z, label, x, y, b, has, todo};
		};

		if(g_actionContext == PesPadMacBridge::ActionContext::Attack)
		{
			// Diamond: Through top, Pass left, Shoot right, Cross bottom (configs/pes-2009.json).
			push(HitZone::Through, "Through", cx, cy - dy, PS2::CControllerInfo::TRIANGLE, true, false);
			push(HitZone::Pass, "Pass", cx - dx, cy, PS2::CControllerInfo::CROSS, true, false);
			push(HitZone::Shoot, "Shoot", cx + dx, cy, PS2::CControllerInfo::SQUARE, true, false);
			push(HitZone::Cross, "Cross", cx, cy + dy, PS2::CControllerInfo::CIRCLE, true, false);
			if(bal)
			{
				// Call for Pass — likely R2; TODO until confirmed with pad (configs/pes-2009-bal.json).
				push(HitZone::CallForPass, "CallPass", cx - dx, cy + dy, PS2::CControllerInfo::R2, true, true);
			}
		}
		else
		{
			// Defend: provisional conventional PES face map; config marks these TODO until pad-confirmed.
			push(HitZone::Press, "Press", cx - dx, cy, PS2::CControllerInfo::CROSS, true, true);
			push(HitZone::Tackle, "Tackle", cx + dx, cy, PS2::CControllerInfo::CIRCLE, true, true);
			if(bal)
			{
				// BaL: no Switch. Call for Pass likely R2 (TODO). Keeper rush provisional on TRIANGLE (TODO).
				push(HitZone::CallForPass, "CallPass", cx, cy - dy, PS2::CControllerInfo::R2, true, true);
				push(HitZone::KeeperRush, "Keeper", cx, cy + dy, PS2::CControllerInfo::TRIANGLE, true, true);
			}
			else
			{
				push(HitZone::SwitchPlayer, "Switch", cx, cy - dy, PS2::CControllerInfo::TRIANGLE, true, true);
				push(HitZone::KeeperRush, "Keeper", cx, cy + dy, PS2::CControllerInfo::R2, true, true);
			}
		}

		// Corner chrome — Pause/Menu stay clear of pitch center.
		push(HitZone::Pause, "Pause", 0.96f, 0.06f, PS2::CControllerInfo::START, true, false);
		push(HitZone::Menu, "Menu", 0.88f, 0.06f, PS2::CControllerInfo::SELECT, true, false);
		// Context toggle (no pad button — flips Attack/Defend).
		push(HitZone::ContextToggle, bal ? "A/D" : "A/D", 0.96f, 0.94f, PS2::CControllerInfo::CROSS, false, false);
	}

	HitZone HitTestActions(const QPointF& pos, qreal width, qreal height, ActionSlot* matched)
	{
		if(width < 1.0 || height < 1.0)
		{
			return HitZone::None;
		}
		ActionSlot zoneSlots[12];
		int count = 0;
		BuildActionSlots(zoneSlots, count);
		const float minSide = static_cast<float>(std::min(width, height));
		const float radiusPx = ActionRadiusNorm() * minSide;
		const float r2 = radiusPx * radiusPx;

		HitZone best = HitZone::None;
		float bestDist2 = r2;
		ActionSlot bestSlot{};
		for(int i = 0; i < count; ++i)
		{
			const float ax = zoneSlots[i].nx * static_cast<float>(width);
			const float ay = zoneSlots[i].ny * static_cast<float>(height);
			const float dx = static_cast<float>(pos.x()) - ax;
			const float dy = static_cast<float>(pos.y()) - ay;
			const float d2 = dx * dx + dy * dy;
			if(d2 <= bestDist2)
			{
				bestDist2 = d2;
				best = zoneSlots[i].zone;
				bestSlot = zoneSlots[i];
			}
		}
		if(matched && best != HitZone::None)
		{
			*matched = bestSlot;
		}
		return best;
	}

	void ClearHeldActionButton()
	{
		if(g_heldHasButton)
		{
			CPesPadInjection::GetInstance().SetButton(g_heldButton, false);
		}
		g_heldHasButton = false;
		g_heldZone = HitZone::None;
		g_shootHeld = false;
	}

	void BeginActionHold(const ActionSlot& slot)
	{
		ClearHeldActionButton();
		g_heldZone = slot.zone;
		if(slot.hasButton)
		{
			g_heldButton = slot.button;
			g_heldHasButton = true;
			CPesPadInjection::GetInstance().SetButton(slot.button, true);
		}
		char label[48];
		if(slot.todo)
		{
			std::snprintf(label, sizeof(label), "%s:TODO", slot.label);
		}
		else
		{
			std::snprintf(label, sizeof(label), "%s", slot.label);
		}
		SetLastAction(label);
	}

	enum class FlickKind
	{
		None,
		ChipUp,
		FinesseSide,
	};

	FlickKind ClassifyShootFlick(const QPointF& releasePos)
	{
		if(!g_shootClock.isValid())
		{
			return FlickKind::None;
		}
		const float dx = static_cast<float>(releasePos.x() - g_shootOrigin.x());
		const float dy = static_cast<float>(releasePos.y() - g_shootOrigin.y());
		const float dist = std::sqrt(dx * dx + dy * dy);
		if(dist < FlickMinPx())
		{
			return FlickKind::None;
		}
		// Prefer recent motion if the hold was long (charge then flick).
		float fx = dx;
		float fy = dy;
		if(g_shootSampleClock.isValid() && g_shootSampleClock.elapsed() <= FlickWindowMs())
		{
			fx = static_cast<float>(releasePos.x() - g_shootLast.x());
			fy = static_cast<float>(releasePos.y() - g_shootLast.y());
			const float recent = std::sqrt(fx * fx + fy * fy);
			if(recent < FlickMinPx() * 0.5f)
			{
				fx = dx;
				fy = dy;
			}
		}
		const float ax = std::fabs(fx);
		const float ay = std::fabs(fy);
		if(ay >= ax * 1.15f && fy < 0.0f)
		{
			return FlickKind::ChipUp;
		}
		if(ax >= ay * 1.15f)
		{
			return FlickKind::FinesseSide;
		}
		return FlickKind::None;
	}

	void EndShootHold(const QPointF& releasePos)
	{
		const FlickKind flick = ClassifyShootFlick(releasePos);
		// Always clear Square charge on release.
		CPesPadInjection::GetInstance().SetButton(PS2::CControllerInfo::SQUARE, false);
		g_shootHeld = false;
		g_heldHasButton = false;
		g_heldZone = HitZone::None;

		// Chip / finesse combos stay TODO in configs — detect gesture, do not invent pad chords.
		switch(flick)
		{
		case FlickKind::ChipUp:
			SetLastAction("chip:TODO");
			break;
		case FlickKind::FinesseSide:
			SetLastAction("finesse:TODO");
			break;
		case FlickKind::None:
		default:
			SetLastAction("Shoot");
			break;
		}
	}

	QPixmap BuildStickPixmap(int size, float x, float y, bool active, bool sprintHeld, bool sprintLocked)
	{
		QPixmap pm(size, size);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing, true);

		const QRectF ring = QRectF(1.5, 1.5, size - 3.0, size - 3.0);
		QColor ringColor = active ? QColor(230, 230, 230, 210) : QColor(160, 160, 160, 120);
		if(sprintHeld)
		{
			ringColor = sprintLocked ? QColor(255, 170, 60, 230) : QColor(90, 200, 120, 230);
		}
		p.setPen(QPen(ringColor, 2.0));
		p.setBrush(QColor(20, 20, 20, active ? 90 : 50));
		p.drawEllipse(ring);

		const float knobR = size * 0.18f;
		const float travel = (size * 0.5f) - knobR - 3.0f;
		const QPointF center(size * 0.5, size * 0.5);
		const QPointF knob = center + QPointF(x * travel, y * travel);
		p.setPen(Qt::NoPen);
		p.setBrush(sprintHeld ? QColor(255, 220, 120, 240) : QColor(240, 240, 240, active ? 230 : 140));
		p.drawEllipse(knob, knobR, knobR);
		return pm;
	}

	QPixmap BuildActionPixmap(int size)
	{
		QPixmap pm(size, size);
		pm.fill(Qt::transparent);
		QPainter p(&pm);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setRenderHint(QPainter::TextAntialiasing, true);

		ActionSlot zoneSlots[12];
		int count = 0;
		BuildActionSlots(zoneSlots, count);

		const bool bal = g_profile == PesPadMacBridge::Profile::BaL;
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(18, 22, 28, 160));
		p.drawRoundedRect(QRectF(1, 1, size - 2, size - 2), 8, 8);

		p.setPen(QColor(200, 210, 220, 220));
		p.setFont(QFont(QStringLiteral("Helvetica"), 8, QFont::Bold));
		p.drawText(QRectF(4, 2, size - 8, 12), Qt::AlignLeft | Qt::AlignVCenter,
		           bal ? QStringLiteral("BaL") : QStringLiteral("Match"));
		p.drawText(QRectF(4, 2, size - 8, 12), Qt::AlignRight | Qt::AlignVCenter,
		           g_actionContext == PesPadMacBridge::ActionContext::Attack ? QStringLiteral("ATK") : QStringLiteral("DEF"));

		auto drawZone = [&](const ActionSlot& s) {
			if(s.zone == HitZone::Pause || s.zone == HitZone::Menu || s.zone == HitZone::ContextToggle)
			{
				return;
			}
			// Map pitch-normalized zones into the chrome square (right-cluster only).
			const float localX = (s.nx - (bal ? 0.70f : 0.62f)) / (bal ? 0.28f : 0.36f);
			const float localY = (s.ny - (bal ? 0.55f : 0.35f)) / (bal ? 0.40f : 0.45f);
			const float px = std::clamp(localX, 0.08f, 0.92f) * size;
			const float py = std::clamp(localY, 0.18f, 0.92f) * size;
			const bool held = g_heldZone == s.zone;
			QColor fill = held ? QColor(255, 200, 80, 230) : QColor(70, 110, 160, 200);
			if(s.todo)
			{
				fill = held ? QColor(255, 160, 90, 230) : QColor(120, 90, 70, 200);
			}
			p.setPen(QPen(QColor(230, 230, 230, 180), 1.0));
			p.setBrush(fill);
			const float r = size * 0.12f;
			p.drawEllipse(QPointF(px, py), r, r);
			p.setPen(QColor(245, 245, 245, 240));
			p.setFont(QFont(QStringLiteral("Helvetica"), 6));
			p.drawText(QRectF(px - r, py - 5, r * 2, 10), Qt::AlignCenter, QString::fromUtf8(s.label).left(6));
		};

		for(int i = 0; i < count; ++i)
		{
			drawZone(zoneSlots[i]);
		}
		return pm;
	}
}

void PesPadMacBridge::BootstrapFromEnvironment()
{
	CPesPadInjection::GetInstance().ConfigureFromEnvironment();
	const char* profile = std::getenv("PES_PAD_PROFILE");
	if(profile && profile[0] != '\0')
	{
		ApplyCliProfile(QString::fromUtf8(profile));
	}
	const char* ctx = std::getenv("PES_PAD_CONTEXT");
	if(ctx && ctx[0] != '\0')
	{
		if(std::strcmp(ctx, "defend") == 0 || std::strcmp(ctx, "def") == 0 || std::strcmp(ctx, "1") == 0)
		{
			g_actionContext = ActionContext::Defend;
		}
		else
		{
			g_actionContext = ActionContext::Attack;
		}
	}
}

void PesPadMacBridge::ApplyCliMode(const QString& mode)
{
	if(mode.isEmpty())
	{
		return;
	}
	CPesPadInjection::GetInstance().SetModeFromString(mode.toStdString());
}

void PesPadMacBridge::ApplyCliProfile(const QString& profile)
{
	if(profile.isEmpty())
	{
		return;
	}
	const QString lower = profile.toLower();
	if(lower == QLatin1String("bal") || lower == QLatin1String("legend") || lower == QLatin1String("becomealegend") ||
	   lower == QLatin1String("pes-2009-bal"))
	{
		g_profile = Profile::BaL;
	}
	else
	{
		g_profile = Profile::Match;
	}
}

bool PesPadMacBridge::IsCycleHotkey(const QKeyEvent* event)
{
	if(event == nullptr)
	{
		return false;
	}
	if(event->key() == Qt::Key_F9)
	{
		return true;
	}
	const auto mods = event->modifiers();
	return event->key() == Qt::Key_I &&
	       mods.testFlag(Qt::ControlModifier) &&
	       mods.testFlag(Qt::ShiftModifier);
}

bool PesPadMacBridge::CycleMode()
{
	CPesPadInjection::GetInstance().CycleMode();
	ClearStickMotion(true);
	ClearHeldActionButton();
	g_lastLeftTapValid = false;
	SetLastAction("-");
	return true;
}

bool PesPadMacBridge::CycleProfile()
{
	g_profile = (g_profile == Profile::Match) ? Profile::BaL : Profile::Match;
	ClearHeldActionButton();
	SetLastAction("-");
	RefreshActionViz(nullptr);
	return true;
}

bool PesPadMacBridge::CycleActionContext()
{
	g_actionContext = (g_actionContext == ActionContext::Attack) ? ActionContext::Defend : ActionContext::Attack;
	ClearHeldActionButton();
	SetLastAction("-");
	RefreshActionViz(nullptr);
	return true;
}

PesPadMacBridge::Profile PesPadMacBridge::GetProfile()
{
	return g_profile;
}

PesPadMacBridge::ActionContext PesPadMacBridge::GetActionContext()
{
	return g_actionContext;
}

const char* PesPadMacBridge::ProfileName()
{
	return g_profile == Profile::BaL ? "bal" : "match";
}

const char* PesPadMacBridge::ActionContextName()
{
	return g_actionContext == ActionContext::Defend ? "defend" : "attack";
}

bool PesPadMacBridge::HandleKeyPress(QKeyEvent* event)
{
	auto& inject = CPesPadInjection::GetInstance();

	if(IsCycleHotkey(event))
	{
		CycleMode();
		return true;
	}

	const auto mods = event->modifiers();
	if(mods.testFlag(Qt::ControlModifier) && mods.testFlag(Qt::ShiftModifier))
	{
		if(event->key() == Qt::Key_P)
		{
			CycleProfile();
			return true;
		}
		if(event->key() == Qt::Key_A)
		{
			CycleActionContext();
			return true;
		}
	}

	if(!inject.IsActive())
	{
		return false;
	}

	switch(event->key())
	{
	case Qt::Key_F5:
		CycleActionContext();
		return true;
	case Qt::Key_F6:
		CycleProfile();
		return true;
	case Qt::Key_F7:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			g_sprintLocked = !g_sprintLocked;
			PublishSprint();
			return true;
		}
		break;
	case Qt::Key_F10:
		inject.SetButton(PS2::CControllerInfo::CROSS, true);
		SetLastAction("Pass/Press");
		return true;
	case Qt::Key_F11:
		inject.SetButton(PS2::CControllerInfo::CIRCLE, true);
		SetLastAction("Cross/Tackle");
		return true;
	case Qt::Key_F8:
		inject.SetButton(PS2::CControllerInfo::START, true);
		SetLastAction("Pause");
		return true;
	case Qt::Key_1:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			inject.SetButton(PS2::CControllerInfo::CROSS, true);
			SetLastAction(g_actionContext == ActionContext::Attack ? "Pass" : "Press:TODO");
			return true;
		}
		break;
	case Qt::Key_2:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			inject.SetButton(PS2::CControllerInfo::TRIANGLE, true);
			SetLastAction(g_actionContext == ActionContext::Attack ? "Through" : (g_profile == Profile::BaL ? "CallPass:TODO" : "Switch:TODO"));
			return true;
		}
		break;
	case Qt::Key_3:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			inject.SetButton(PS2::CControllerInfo::SQUARE, true);
			g_shootHeld = g_actionContext == ActionContext::Attack;
			SetLastAction(g_actionContext == ActionContext::Attack ? "Shoot" : "Tackle:TODO");
			return true;
		}
		break;
	case Qt::Key_4:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			if(g_actionContext == ActionContext::Attack)
			{
				inject.SetButton(PS2::CControllerInfo::CIRCLE, true);
				SetLastAction("Cross");
			}
			else
			{
				inject.SetButton(PS2::CControllerInfo::R2, true);
				SetLastAction("Keeper:TODO");
			}
			return true;
		}
		break;
	case Qt::Key_5:
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer && g_profile == Profile::BaL)
		{
			inject.SetButton(PS2::CControllerInfo::R2, true);
			SetLastAction("CallPass:TODO");
			return true;
		}
		break;
	case Qt::Key_Left:
		inject.SetButton(PS2::CControllerInfo::DPAD_LEFT, true);
		return true;
	case Qt::Key_Right:
		inject.SetButton(PS2::CControllerInfo::DPAD_RIGHT, true);
		return true;
	case Qt::Key_Up:
		inject.SetButton(PS2::CControllerInfo::DPAD_UP, true);
		return true;
	case Qt::Key_Down:
		inject.SetButton(PS2::CControllerInfo::DPAD_DOWN, true);
		return true;
	default:
		break;
	}
	return false;
}

bool PesPadMacBridge::HandleKeyRelease(QKeyEvent* event)
{
	if(IsCycleHotkey(event))
	{
		return true;
	}

	const auto mods = event->modifiers();
	if(mods.testFlag(Qt::ControlModifier) && mods.testFlag(Qt::ShiftModifier))
	{
		if(event->key() == Qt::Key_P || event->key() == Qt::Key_A)
		{
			return true;
		}
	}

	auto& inject = CPesPadInjection::GetInstance();
	if(!inject.IsActive())
	{
		return false;
	}

	switch(event->key())
	{
	case Qt::Key_F5:
	case Qt::Key_F6:
		return true;
	case Qt::Key_F7:
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_F10:
		inject.SetButton(PS2::CControllerInfo::CROSS, false);
		return true;
	case Qt::Key_F11:
		inject.SetButton(PS2::CControllerInfo::CIRCLE, false);
		return true;
	case Qt::Key_F8:
		inject.SetButton(PS2::CControllerInfo::START, false);
		return true;
	case Qt::Key_1:
		inject.SetButton(PS2::CControllerInfo::CROSS, false);
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_2:
		inject.SetButton(PS2::CControllerInfo::TRIANGLE, false);
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_3:
		inject.SetButton(PS2::CControllerInfo::SQUARE, false);
		g_shootHeld = false;
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_4:
		inject.SetButton(PS2::CControllerInfo::CIRCLE, false);
		inject.SetButton(PS2::CControllerInfo::R2, false);
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_5:
		inject.SetButton(PS2::CControllerInfo::R2, false);
		return inject.GetMode() == CPesPadInjection::Mode::Pointer;
	case Qt::Key_Left:
		inject.SetButton(PS2::CControllerInfo::DPAD_LEFT, false);
		return true;
	case Qt::Key_Right:
		inject.SetButton(PS2::CControllerInfo::DPAD_RIGHT, false);
		return true;
	case Qt::Key_Up:
		inject.SetButton(PS2::CControllerInfo::DPAD_UP, false);
		return true;
	case Qt::Key_Down:
		inject.SetButton(PS2::CControllerInfo::DPAD_DOWN, false);
		return true;
	default:
		break;
	}
	return false;
}

bool PesPadMacBridge::HandleMouseMove(QMouseEvent* event)
{
	auto& inject = CPesPadInjection::GetInstance();
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return false;
	}

	const QPointF pos = MouseLocalPos(event);
	if(g_stickDragging)
	{
		ApplyStickFromPoint(pos);
		RefreshStickViz(nullptr);
		return true;
	}
	if(g_shootHeld)
	{
		g_shootLast = pos;
		g_shootSampleClock.restart();
		RefreshActionViz(nullptr);
		return true;
	}
	return false;
}

bool PesPadMacBridge::HandleMousePress(QMouseEvent* event, qreal viewportWidth, qreal viewportHeight)
{
	auto& inject = CPesPadInjection::GetInstance();
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return false;
	}

	const qreal width = viewportWidth > 0 ? viewportWidth : g_lastViewportW;
	const qreal height = viewportHeight > 0 ? viewportHeight : g_lastViewportH;
	g_lastViewportW = width;
	g_lastViewportH = height;

	const QPointF pos = MouseLocalPos(event);

	// Right-click: toggle Attack/Defend context (possession unknown without game memory).
	if(event->button() == Qt::RightButton)
	{
		CycleActionContext();
		return true;
	}
	// Middle-click: Pause (START).
	if(event->button() == Qt::MiddleButton)
	{
		inject.SetButton(PS2::CControllerInfo::START, true);
		g_heldZone = HitZone::Pause;
		g_heldButton = PS2::CControllerInfo::START;
		g_heldHasButton = true;
		SetLastAction("Pause");
		RefreshActionViz(nullptr);
		return true;
	}
	if(event->button() != Qt::LeftButton)
	{
		return false;
	}

	ActionSlot hitSlot{};
	const HitZone zone = HitTestActions(pos, width, height, &hitSlot);
	if(zone == HitZone::ContextToggle)
	{
		CycleActionContext();
		return true;
	}
	if(zone != HitZone::None && zone != HitZone::StickHalf)
	{
		if(zone == HitZone::Shoot)
		{
			BeginActionHold(hitSlot);
			g_shootHeld = true;
			g_shootOrigin = pos;
			g_shootLast = pos;
			g_shootClock.restart();
			g_shootSampleClock.restart();
		}
		else
		{
			BeginActionHold(hitSlot);
		}
		RefreshActionViz(nullptr);
		return true;
	}

	const bool leftHalf = pos.x() < (width * 0.5);
	if(leftHalf)
	{
		MaybeToggleSprintLock(pos);
		RememberLeftTap(pos);
		g_stickDragging = true;
		g_stickOrigin = pos;
		g_stickX = 0.0f;
		g_stickY = 0.0f;
		g_stickMag = 0.0f;
		inject.SetLeftStickNorm(0.0f, 0.0f);
		UpdateSprintFromMagnitude(0.0f);
		RefreshStickViz(nullptr);
		return true;
	}

	// Right half miss (outside button radii): ignore — do not fire legacy bare CROSS.
	return true;
}

bool PesPadMacBridge::HandleMouseRelease(QMouseEvent* event)
{
	auto& inject = CPesPadInjection::GetInstance();
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return false;
	}

	const QPointF pos = MouseLocalPos(event);

	if(event->button() == Qt::RightButton)
	{
		return true;
	}
	if(event->button() == Qt::MiddleButton)
	{
		inject.SetButton(PS2::CControllerInfo::START, false);
		if(g_heldZone == HitZone::Pause)
		{
			g_heldHasButton = false;
			g_heldZone = HitZone::None;
		}
		RefreshActionViz(nullptr);
		return true;
	}
	if(event->button() != Qt::LeftButton)
	{
		return false;
	}

	if(g_stickDragging)
	{
		ClearStickMotion(false);
		RefreshStickViz(nullptr);
		return true;
	}

	if(g_shootHeld || g_heldZone == HitZone::Shoot)
	{
		EndShootHold(pos);
		RefreshActionViz(nullptr);
		return true;
	}

	if(g_heldZone != HitZone::None)
	{
		ClearHeldActionButton();
		RefreshActionViz(nullptr);
		return true;
	}
	return true;
}

void PesPadMacBridge::CurrentStickNorm(float& outX, float& outY)
{
	outX = g_stickX;
	outY = g_stickY;
}

float PesPadMacBridge::CurrentStickMagnitude()
{
	return g_stickMag;
}

bool PesPadMacBridge::IsStickActive()
{
	return g_stickDragging;
}

bool PesPadMacBridge::IsSprintHeld()
{
	return g_sprintLocked || (g_stickDragging && g_sprintAuto);
}

bool PesPadMacBridge::IsSprintLocked()
{
	return g_sprintLocked;
}

const char* PesPadMacBridge::SprintStateName()
{
	if(g_sprintLocked)
	{
		return "lock";
	}
	if(g_stickDragging && g_sprintAuto)
	{
		return "auto";
	}
	return "off";
}

const char* PesPadMacBridge::LastActionName()
{
	return g_lastActionName;
}

QString PesPadMacBridge::HudText()
{
	auto& inject = CPesPadInjection::GetInstance();
	const QString base = QString::fromStdString(inject.DebugHud());
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return base;
	}

	return QStringLiteral("%1 | %2/%3 stick:%4 R1:%5 sprint:%6 act:%7")
	    .arg(base)
	    .arg(QLatin1String(ProfileName()))
	    .arg(QLatin1String(ActionContextName()))
	    .arg(g_stickMag, 0, 'f', 2)
	    .arg(IsSprintHeld() ? QLatin1Char('1') : QLatin1Char('0'))
	    .arg(QLatin1String(SprintStateName()))
	    .arg(QLatin1String(g_lastActionName));
}

QLabel* PesPadMacBridge::EnsureStickVizLabel(QWidget* parent)
{
	auto* label = new QLabel(parent);
	label->setFixedSize(48, 48);
	label->setToolTip(QStringLiteral("Floating stick (left-half drag). Green=auto sprint, amber=locked. Double-tap left half or F7 to lock."));
	g_stickVizLabel = label;
	RefreshStickViz(label);
	return label;
}

void PesPadMacBridge::RefreshStickViz(QLabel* stickLabel)
{
	QLabel* label = stickLabel ? stickLabel : g_stickVizLabel;
	if(!label)
	{
		return;
	}
	if(stickLabel)
	{
		g_stickVizLabel = stickLabel;
	}
	const bool pointer = CPesPadInjection::GetInstance().GetMode() == CPesPadInjection::Mode::Pointer;
	label->setVisible(pointer || g_stickDragging || g_sprintLocked);
	label->setPixmap(BuildStickPixmap(
	    48,
	    g_stickX,
	    g_stickY,
	    pointer && (g_stickDragging || g_sprintLocked || g_stickMag > 0.0f),
	    IsSprintHeld(),
	    g_sprintLocked));
}

QLabel* PesPadMacBridge::EnsureActionVizLabel(QWidget* parent)
{
	auto* label = new QLabel(parent);
	label->setFixedSize(72, 72);
	label->setToolTip(QStringLiteral(
	    "Contextual actions (right-half hit zones). Right-click or F5 = Attack/Defend. "
	    "Ctrl+Shift+P or F6 = Match/BaL. Shoot hold=Square; flick up/side = chip/finesse TODO."));
	g_actionVizLabel = label;
	RefreshActionViz(label);
	return label;
}

void PesPadMacBridge::RefreshActionViz(QLabel* actionLabel)
{
	QLabel* label = actionLabel ? actionLabel : g_actionVizLabel;
	if(!label)
	{
		return;
	}
	if(actionLabel)
	{
		g_actionVizLabel = actionLabel;
	}
	const bool pointer = CPesPadInjection::GetInstance().GetMode() == CPesPadInjection::Mode::Pointer;
	label->setVisible(pointer);
	if(pointer)
	{
		label->setPixmap(BuildActionPixmap(72));
	}
}

void PesPadMacBridge::AnnounceMode(QWidget* host, QLabel* msgLabel, QLabel* padLabel)
{
	const QString hud = HudText();
	std::fprintf(stderr, "[PES] %s\n", hud.toUtf8().constData());
	std::fflush(stderr);
	RefreshStickViz(nullptr);
	RefreshActionViz(nullptr);

	if(padLabel)
	{
		padLabel->setText(hud);
	}
	if(msgLabel)
	{
		msgLabel->setText(hud);
	}
	if(host)
	{
		QString base = host->windowTitle();
		const QString marker = QStringLiteral(" | pad-inject:");
		const int cut = base.indexOf(marker);
		if(cut >= 0)
		{
			base = base.left(cut);
		}
		if(base.isEmpty() || base == QStringLiteral("Play!"))
		{
			host->setWindowTitle(QString("Play! — %1").arg(hud));
		}
		else
		{
			host->setWindowTitle(QString("%1%2%3/%4")
			                         .arg(base, marker,
			                              QString::fromUtf8(CPesPadInjection::GetInstance().ModeName()),
			                              QString::fromUtf8(ProfileName())));
		}
	}

	if(auto* mainWindow = qobject_cast<QMainWindow*>(host))
	{
		if(auto* bar = mainWindow->statusBar())
		{
			bar->show();
			bar->showMessage(hud, 8000);
		}
	}
}
