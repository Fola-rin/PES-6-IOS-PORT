#include "PesPadMacBridge.h"
#include "input/PesPadInjection.h"

#include <QElapsedTimer>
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

	float ClampNorm(float v)
	{
		return std::clamp(v, -1.0f, 1.0f);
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
		// Rescale so exit from deadzone starts at 0 deflection.
		const float scaled = (mag - dz) / (1.0f - dz);
		const float factor = scaled / mag;
		x = ClampNorm(x * factor);
		y = ClampNorm(y * factor);
		mag = std::min(1.0f, scaled);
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
}

void PesPadMacBridge::BootstrapFromEnvironment()
{
	CPesPadInjection::GetInstance().ConfigureFromEnvironment();
}

void PesPadMacBridge::ApplyCliMode(const QString& mode)
{
	if(mode.isEmpty())
	{
		return;
	}
	CPesPadInjection::GetInstance().SetModeFromString(mode.toStdString());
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
	// Reliable on MacBook (F9 is often Mission Control / needs Fn).
	const auto mods = event->modifiers();
	return event->key() == Qt::Key_I &&
	       mods.testFlag(Qt::ControlModifier) &&
	       mods.testFlag(Qt::ShiftModifier);
}

bool PesPadMacBridge::CycleMode()
{
	CPesPadInjection::GetInstance().CycleMode();
	ClearStickMotion(true);
	g_lastLeftTapValid = false;
	return true;
}

bool PesPadMacBridge::HandleKeyPress(QKeyEvent* event)
{
	auto& inject = CPesPadInjection::GetInstance();

	if(IsCycleHotkey(event))
	{
		CycleMode();
		return true;
	}

	if(!inject.IsActive())
	{
		return false;
	}

	// Manual pulses useful while proving menus (hardcoded or pointer).
	switch(event->key())
	{
	case Qt::Key_F7:
		// Debug: toggle sprint lock without double-tap.
		if(inject.GetMode() == CPesPadInjection::Mode::Pointer)
		{
			g_sprintLocked = !g_sprintLocked;
			PublishSprint();
			return true;
		}
		break;
	case Qt::Key_F10:
		inject.SetButton(PS2::CControllerInfo::CROSS, true);
		return true;
	case Qt::Key_F11:
		inject.SetButton(PS2::CControllerInfo::CIRCLE, true);
		return true;
	case Qt::Key_F8:
		inject.SetButton(PS2::CControllerInfo::START, true);
		return true;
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

	auto& inject = CPesPadInjection::GetInstance();
	if(!inject.IsActive())
	{
		return false;
	}

	switch(event->key())
	{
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
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer || !g_stickDragging)
	{
		return false;
	}
	ApplyStickFromPoint(MouseLocalPos(event));
	RefreshStickViz(nullptr);
	return true;
}

bool PesPadMacBridge::HandleMousePress(QMouseEvent* event, qreal viewportWidth)
{
	auto& inject = CPesPadInjection::GetInstance();
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return false;
	}

	const qreal width = viewportWidth > 0 ? viewportWidth : 1.0;
	const QPointF pos = MouseLocalPos(event);
	const bool leftHalf = pos.x() < (width * 0.5);

	if(event->button() == Qt::LeftButton)
	{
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
		inject.SetButton(PS2::CControllerInfo::CROSS, true);
		return true;
	}
	if(event->button() == Qt::RightButton)
	{
		inject.SetButton(PS2::CControllerInfo::CIRCLE, true);
		return true;
	}
	if(event->button() == Qt::MiddleButton)
	{
		inject.SetButton(PS2::CControllerInfo::SQUARE, true);
		return true;
	}
	return false;
}

bool PesPadMacBridge::HandleMouseRelease(QMouseEvent* event)
{
	auto& inject = CPesPadInjection::GetInstance();
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return false;
	}

	if(event->button() == Qt::LeftButton)
	{
		if(g_stickDragging)
		{
			// Recenter stick; keep R1 only if sprint is locked.
			ClearStickMotion(false);
			RefreshStickViz(nullptr);
			return true;
		}
		inject.SetButton(PS2::CControllerInfo::CROSS, false);
		return true;
	}
	if(event->button() == Qt::RightButton)
	{
		inject.SetButton(PS2::CControllerInfo::CIRCLE, false);
		return true;
	}
	if(event->button() == Qt::MiddleButton)
	{
		inject.SetButton(PS2::CControllerInfo::SQUARE, false);
		return true;
	}
	return false;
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

QString PesPadMacBridge::HudText()
{
	auto& inject = CPesPadInjection::GetInstance();
	const QString base = QString::fromStdString(inject.DebugHud());
	if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
	{
		return base;
	}

	return QStringLiteral("%1 | stick:%2 R1:%3 sprint:%4 dz:%5 on:%6/off:%7")
	    .arg(base)
	    .arg(g_stickMag, 0, 'f', 2)
	    .arg(IsSprintHeld() ? QLatin1Char('1') : QLatin1Char('0'))
	    .arg(QLatin1String(SprintStateName()))
	    .arg(Deadzone(), 0, 'f', 2)
	    .arg(SprintOnThreshold(), 0, 'f', 2)
	    .arg(SprintOffThreshold(), 0, 'f', 2);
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

void PesPadMacBridge::AnnounceMode(QWidget* host, QLabel* msgLabel, QLabel* padLabel)
{
	const QString hud = HudText();
	std::fprintf(stderr, "[PES] %s\n", hud.toUtf8().constData());
	std::fflush(stderr);
	RefreshStickViz(nullptr);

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
		// Preserve boot title (e.g. "Play! - [ SLES_… ]") and append inject status.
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
			host->setWindowTitle(QString("%1%2%3").arg(base, marker, QString::fromUtf8(CPesPadInjection::GetInstance().ModeName())));
		}
	}

	if(auto* mainWindow = qobject_cast<QMainWindow*>(host))
	{
		if(auto* bar = mainWindow->statusBar())
		{
			// Fullscreen normally hides the bar — show it so the user can see the mode change.
			bar->show();
			bar->showMessage(hud, 8000);
		}
	}
}
