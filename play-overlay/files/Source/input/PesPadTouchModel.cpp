#include "PesPadTouchModel.h"
#include "PesPadInjection.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace PesPadTouchModel
{
	namespace
	{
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

		float g_stickRadiusPx = 0.0f;
		float g_deadzone = 0.0f;
		float g_sprintOn = 0.0f;
		float g_sprintOff = 0.0f;
		float g_actionRadiusNorm = 0.0f;
		int64_t g_flickWindowMs = 0;
		float g_flickMinPx = 0.0f;
		int64_t g_doubleTapWindowMs = 320;
		bool g_doubleTapLock = true;

		Profile g_profile = Profile::Match;
		ActionContext g_actionContext = ActionContext::Attack;

		bool g_stickDragging = false;
		int g_stickTouchId = -1;
		Point g_stickOrigin{};
		float g_stickX = 0.0f;
		float g_stickY = 0.0f;
		float g_stickMag = 0.0f;
		bool g_sprintAuto = false;
		bool g_sprintLocked = false;

		bool g_lastLeftTapValid = false;
		Point g_lastLeftTapPos{};
		int64_t g_lastLeftTapMs = 0;

		enum class HitZone
		{
			None = 0,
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

		struct ActionSlot
		{
			HitZone zone;
			const char* label;
			float nx;
			float ny;
			PS2::CControllerInfo::BUTTON button;
			bool hasButton;
			bool todo;
		};

		HitZone g_heldZone = HitZone::None;
		PS2::CControllerInfo::BUTTON g_heldButton = PS2::CControllerInfo::CROSS;
		bool g_heldHasButton = false;
		int g_actionTouchId = -1;
		char g_lastActionName[48] = "-";

		bool g_shootHeld = false;
		Point g_shootOrigin{};
		Point g_shootLast{};
		int64_t g_shootStartMs = 0;
		int64_t g_shootSampleMs = 0;

		float g_lastViewportW = 1280.0f;
		float g_lastViewportH = 720.0f;

		bool g_inited = false;

		void EnsureDefaults()
		{
			if(g_inited)
			{
				return;
			}
			g_inited = true;
			g_stickRadiusPx = std::max(24.0f, EnvFloat("PES_STICK_RADIUS_PX", 96.0f));
			g_deadzone = std::clamp(EnvFloat("PES_STICK_DEADZONE", 0.12f), 0.0f, 0.9f);
			g_sprintOn = std::clamp(EnvFloat("PES_SPRINT_ON", 0.75f), 0.05f, 1.0f);
			g_sprintOff = std::clamp(EnvFloat("PES_SPRINT_OFF", 0.65f), 0.0f, g_sprintOn - 0.01f);
			g_actionRadiusNorm = std::clamp(EnvFloat("PES_ACTION_RADIUS", 0.055f), 0.03f, 0.12f);
			g_flickWindowMs = static_cast<int64_t>(std::max(40.0f, EnvFloat("PES_FLICK_WINDOW_MS", 80.0f)));
			g_flickMinPx = std::max(8.0f, EnvFloat("PES_FLICK_MIN_PX", 28.0f));
			g_doubleTapWindowMs = static_cast<int64_t>(std::max(80.0f, EnvFloat("PES_SPRINT_DOUBLE_TAP_MS", 320.0f)));
			const char* dt = std::getenv("PES_SPRINT_DOUBLE_TAP");
			if(dt && dt[0] != '\0')
			{
				g_doubleTapLock = !(dt[0] == '0' || dt[0] == 'f' || dt[0] == 'F' || dt[0] == 'n' || dt[0] == 'N');
			}
		}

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
			if(!g_sprintAuto && mag >= g_sprintOn)
			{
				g_sprintAuto = true;
			}
			else if(g_sprintAuto && mag < g_sprintOff)
			{
				g_sprintAuto = false;
			}
			PublishSprint();
		}

		void ApplyDeadzone(float& x, float& y, float& mag)
		{
			const float dz = g_deadzone;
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

		void ApplyStickFromPoint(const Point& pos)
		{
			const float radius = g_stickRadiusPx;
			const float dx = pos.x - g_stickOrigin.x;
			const float dy = pos.y - g_stickOrigin.y;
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
			g_stickTouchId = -1;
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

		bool MaybeToggleSprintLock(const Point& pos, int64_t nowMs)
		{
			if(!g_doubleTapLock || !g_lastLeftTapValid)
			{
				return false;
			}
			if(nowMs - g_lastLeftTapMs > g_doubleTapWindowMs)
			{
				return false;
			}
			const float dx = pos.x - g_lastLeftTapPos.x;
			const float dy = pos.y - g_lastLeftTapPos.y;
			const float dist = std::sqrt(dx * dx + dy * dy);
			if(dist > 56.0f)
			{
				return false;
			}
			g_sprintLocked = !g_sprintLocked;
			PublishSprint();
			return true;
		}

		void RememberLeftTap(const Point& pos, int64_t nowMs)
		{
			g_lastLeftTapPos = pos;
			g_lastLeftTapMs = nowMs;
			g_lastLeftTapValid = true;
		}

		void BuildActionSlots(ActionSlot* out, int& count)
		{
			count = 0;
			const bool bal = g_profile == Profile::BaL;
			const float cx = bal ? 0.84f : 0.78f;
			const float cy = bal ? 0.72f : 0.55f;
			const float dx = bal ? 0.10f : 0.12f;
			const float dy = bal ? 0.12f : 0.15f;

			auto push = [&](HitZone z, const char* label, float x, float y, PS2::CControllerInfo::BUTTON b, bool has, bool todo) {
				out[count++] = ActionSlot{z, label, x, y, b, has, todo};
			};

			if(g_actionContext == ActionContext::Attack)
			{
				push(HitZone::Through, "Through", cx, cy - dy, PS2::CControllerInfo::TRIANGLE, true, false);
				push(HitZone::Pass, "Pass", cx - dx, cy, PS2::CControllerInfo::CROSS, true, false);
				push(HitZone::Shoot, "Shoot", cx + dx, cy, PS2::CControllerInfo::SQUARE, true, false);
				push(HitZone::Cross, "Cross", cx, cy + dy, PS2::CControllerInfo::CIRCLE, true, false);
				if(bal)
				{
					push(HitZone::CallForPass, "CallPass", cx - dx, cy + dy, PS2::CControllerInfo::R2, true, true);
				}
			}
			else
			{
				push(HitZone::Press, "Press", cx - dx, cy, PS2::CControllerInfo::CROSS, true, true);
				push(HitZone::Tackle, "Tackle", cx + dx, cy, PS2::CControllerInfo::CIRCLE, true, true);
				if(bal)
				{
					push(HitZone::CallForPass, "CallPass", cx, cy - dy, PS2::CControllerInfo::R2, true, true);
					push(HitZone::KeeperRush, "Keeper", cx, cy + dy, PS2::CControllerInfo::TRIANGLE, true, true);
				}
				else
				{
					push(HitZone::SwitchPlayer, "Switch", cx, cy - dy, PS2::CControllerInfo::TRIANGLE, true, true);
					push(HitZone::KeeperRush, "Keeper", cx, cy + dy, PS2::CControllerInfo::R2, true, true);
				}
			}

			push(HitZone::Pause, "Pause", 0.96f, 0.06f, PS2::CControllerInfo::START, true, false);
			push(HitZone::Menu, "Menu", 0.88f, 0.06f, PS2::CControllerInfo::SELECT, true, false);
			push(HitZone::ContextToggle, "A/D", 0.96f, 0.94f, PS2::CControllerInfo::CROSS, false, false);
		}

		HitZone HitTestActions(const Point& pos, float width, float height, ActionSlot* matched)
		{
			if(width < 1.0f || height < 1.0f)
			{
				return HitZone::None;
			}
			ActionSlot zoneSlots[12];
			int count = 0;
			BuildActionSlots(zoneSlots, count);
			const float minSide = std::min(width, height);
			const float radiusPx = g_actionRadiusNorm * minSide;
			const float r2 = radiusPx * radiusPx;

			HitZone best = HitZone::None;
			float bestDist2 = r2;
			ActionSlot bestSlot{};
			for(int i = 0; i < count; ++i)
			{
				const float ax = zoneSlots[i].nx * width;
				const float ay = zoneSlots[i].ny * height;
				const float dx = pos.x - ax;
				const float dy = pos.y - ay;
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
			g_actionTouchId = -1;
			g_shootHeld = false;
		}

		void BeginActionHold(const ActionSlot& slot, int touchId)
		{
			ClearHeldActionButton();
			g_heldZone = slot.zone;
			g_actionTouchId = touchId;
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

		FlickKind ClassifyShootFlick(const Point& releasePos, int64_t nowMs)
		{
			if(g_shootStartMs <= 0)
			{
				return FlickKind::None;
			}
			const float dx = releasePos.x - g_shootOrigin.x;
			const float dy = releasePos.y - g_shootOrigin.y;
			const float dist = std::sqrt(dx * dx + dy * dy);
			if(dist < g_flickMinPx)
			{
				return FlickKind::None;
			}
			float fx = dx;
			float fy = dy;
			if(g_shootSampleMs > 0 && (nowMs - g_shootSampleMs) <= g_flickWindowMs)
			{
				fx = releasePos.x - g_shootLast.x;
				fy = releasePos.y - g_shootLast.y;
				const float recent = std::sqrt(fx * fx + fy * fy);
				if(recent < g_flickMinPx * 0.5f)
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

		void EndShootHold(const Point& releasePos, int64_t nowMs)
		{
			const FlickKind flick = ClassifyShootFlick(releasePos, nowMs);
			CPesPadInjection::GetInstance().SetButton(PS2::CControllerInfo::SQUARE, false);
			g_shootHeld = false;
			g_heldHasButton = false;
			g_heldZone = HitZone::None;
			g_actionTouchId = -1;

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
	}

	void Reset()
	{
		EnsureDefaults();
		ClearStickMotion(true);
		ClearHeldActionButton();
		g_lastLeftTapValid = false;
		SetLastAction("-");
	}

	void SetProfile(Profile profile)
	{
		EnsureDefaults();
		g_profile = profile;
		ClearHeldActionButton();
		SetLastAction("-");
	}

	void SetActionContext(ActionContext context)
	{
		EnsureDefaults();
		g_actionContext = context;
		ClearHeldActionButton();
		SetLastAction("-");
	}

	Profile GetProfile()
	{
		return g_profile;
	}

	ActionContext GetActionContext()
	{
		return g_actionContext;
	}

	void CycleProfile()
	{
		SetProfile(g_profile == Profile::Match ? Profile::BaL : Profile::Match);
	}

	void CycleActionContext()
	{
		SetActionContext(g_actionContext == ActionContext::Attack ? ActionContext::Defend : ActionContext::Attack);
	}

	const char* ProfileName()
	{
		return g_profile == Profile::BaL ? "bal" : "match";
	}

	const char* ActionContextName()
	{
		return g_actionContext == ActionContext::Defend ? "defend" : "attack";
	}

	const char* LastActionName()
	{
		return g_lastActionName;
	}

	const char* SprintStateName()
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

	bool IsStickActive()
	{
		return g_stickDragging;
	}

	bool IsSprintHeld()
	{
		return g_sprintLocked || (g_stickDragging && g_sprintAuto);
	}

	bool IsSprintLocked()
	{
		return g_sprintLocked;
	}

	void CurrentStickNorm(float& outX, float& outY)
	{
		outX = g_stickX;
		outY = g_stickY;
	}

	float CurrentStickMagnitude()
	{
		return g_stickMag;
	}

	void SetStickRadiusPx(float px)
	{
		EnsureDefaults();
		g_stickRadiusPx = std::max(24.0f, px);
	}

	void SetDeadzone(float dz)
	{
		EnsureDefaults();
		g_deadzone = std::clamp(dz, 0.0f, 0.9f);
	}

	void SetSprintThresholds(float on, float off)
	{
		EnsureDefaults();
		g_sprintOn = std::clamp(on, 0.05f, 1.0f);
		g_sprintOff = std::clamp(off, 0.0f, g_sprintOn - 0.01f);
	}

	void SetActionRadiusNorm(float fraction)
	{
		EnsureDefaults();
		g_actionRadiusNorm = std::clamp(fraction, 0.03f, 0.12f);
	}

	void SetFlickWindowMs(int64_t ms)
	{
		EnsureDefaults();
		g_flickWindowMs = std::max<int64_t>(40, ms);
	}

	void SetFlickMinPx(float px)
	{
		EnsureDefaults();
		g_flickMinPx = std::max(8.0f, px);
	}

	bool OnPress(const Point& pos, float viewportW, float viewportH, int64_t nowMs, int touchId)
	{
		EnsureDefaults();
		auto& inject = CPesPadInjection::GetInstance();
		if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
		{
			return false;
		}

		const float width = viewportW > 0.0f ? viewportW : g_lastViewportW;
		const float height = viewportH > 0.0f ? viewportH : g_lastViewportH;
		g_lastViewportW = width;
		g_lastViewportH = height;

		ActionSlot hitSlot{};
		const HitZone zone = HitTestActions(pos, width, height, &hitSlot);
		if(zone == HitZone::ContextToggle)
		{
			CycleActionContext();
			return true;
		}
		if(zone != HitZone::None)
		{
			if(zone == HitZone::Shoot)
			{
				BeginActionHold(hitSlot, touchId);
				g_shootHeld = true;
				g_shootOrigin = pos;
				g_shootLast = pos;
				g_shootStartMs = nowMs;
				g_shootSampleMs = nowMs;
			}
			else
			{
				BeginActionHold(hitSlot, touchId);
			}
			return true;
		}

		const bool leftHalf = pos.x < (width * 0.5f);
		if(leftHalf)
		{
			MaybeToggleSprintLock(pos, nowMs);
			RememberLeftTap(pos, nowMs);
			g_stickDragging = true;
			g_stickTouchId = touchId;
			g_stickOrigin = pos;
			g_stickX = 0.0f;
			g_stickY = 0.0f;
			g_stickMag = 0.0f;
			inject.SetLeftStickNorm(0.0f, 0.0f);
			UpdateSprintFromMagnitude(0.0f);
			return true;
		}

		return true;
	}

	bool OnMove(const Point& pos, int64_t nowMs, int touchId)
	{
		EnsureDefaults();
		auto& inject = CPesPadInjection::GetInstance();
		if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
		{
			return false;
		}

		if(g_stickDragging && g_stickTouchId == touchId)
		{
			ApplyStickFromPoint(pos);
			return true;
		}
		if(g_shootHeld && g_actionTouchId == touchId)
		{
			g_shootLast = pos;
			g_shootSampleMs = nowMs;
			return true;
		}
		return false;
	}

	bool OnRelease(const Point& pos, int64_t nowMs, int touchId)
	{
		EnsureDefaults();
		auto& inject = CPesPadInjection::GetInstance();
		if(inject.GetMode() != CPesPadInjection::Mode::Pointer)
		{
			return false;
		}

		if(g_stickDragging && g_stickTouchId == touchId)
		{
			ClearStickMotion(false);
			return true;
		}

		if(g_actionTouchId == touchId)
		{
			if(g_shootHeld)
			{
				EndShootHold(pos, nowMs);
			}
			else
			{
				ClearHeldActionButton();
			}
			return true;
		}

		return false;
	}

	void ToggleSprintLock()
	{
		EnsureDefaults();
		g_sprintLocked = !g_sprintLocked;
		PublishSprint();
	}

	void FormatHudSuffix(char* out, size_t outSize)
	{
		EnsureDefaults();
		std::snprintf(out, outSize, "%s/%s stick:%.2f R1:%d sprint:%s act:%s",
		              ProfileName(), ActionContextName(), g_stickMag, IsSprintHeld() ? 1 : 0,
		              SprintStateName(), g_lastActionName);
	}
}
