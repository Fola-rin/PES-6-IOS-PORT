#pragma once

#include "ControllerInfo.h"
#include <cstddef>
#include <cstdint>

// Platform-agnostic touch → DualShock 2 model (Mac pointer + iOS multi-touch).
// Writes into CPesPadInjection; call once per contact event, not per emulated frame.
namespace PesPadTouchModel
{
	enum class Profile
	{
		Match = 0,
		BaL,
	};

	enum class ActionContext
	{
		Attack = 0,
		Defend,
	};

	struct Point
	{
		float x = 0.0f;
		float y = 0.0f;
	};

	void Reset();
	void SetProfile(Profile profile);
	void SetActionContext(ActionContext context);
	Profile GetProfile();
	ActionContext GetActionContext();
	void CycleProfile();
	void CycleActionContext();

	const char* ProfileName();
	const char* ActionContextName();
	const char* LastActionName();
	const char* SprintStateName();
	bool IsStickActive();
	bool IsSprintHeld();
	bool IsSprintLocked();
	void CurrentStickNorm(float& outX, float& outY);
	float CurrentStickMagnitude();

	// Tunables (defaults match configs/pes-2009.json; env overrides on Mac).
	void SetStickRadiusPx(float px);
	void SetDeadzone(float dz);
	void SetSprintThresholds(float on, float off);
	void SetActionRadiusNorm(float fraction);
	void SetFlickWindowMs(int64_t ms);
	void SetFlickMinPx(float px);

	// Contact API — viewport size in points; nowMs from a monotonic clock.
	bool OnPress(const Point& pos, float viewportW, float viewportH, int64_t nowMs, int touchId);
	bool OnMove(const Point& pos, int64_t nowMs, int touchId);
	bool OnRelease(const Point& pos, int64_t nowMs, int touchId);
	void ToggleSprintLock();

	// Compact HUD fragment: "match/attack stick:0.82 R1:1 sprint:auto act:Pass"
	void FormatHudSuffix(char* out, size_t outSize);
}
