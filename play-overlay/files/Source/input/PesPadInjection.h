#pragma once

#include "ControllerInfo.h"
#include "PadInterface.h"
#include <array>
#include <cstdint>
#include <list>
#include <mutex>
#include <string>

// Virtual DualShock 2 state for PES Mac/iOS layers.
// Applied once per emulated frame from CPH_GenericInput::Update — no extra lag.
class CPesPadInjection
{
public:
	enum class Mode
	{
		Off = 0,
		Hardcoded,
		Pointer,
	};

	static CPesPadInjection& GetInstance();

	void ConfigureFromEnvironment();
	void SetModeFromString(const std::string& value);

	Mode GetMode() const;
	void SetMode(Mode mode);
	Mode CycleMode();

	bool IsActive() const;

	// Normalized stick: -1..1 → 0x00..0xFF (neutral 0x7F). Y: -1 up, +1 down.
	void SetLeftStickNorm(float x, float y);
	void SetRightStickNorm(float x, float y);
	void SetAxisByte(PS2::CControllerInfo::BUTTON axis, uint8 value);
	void SetButton(PS2::CControllerInfo::BUTTON button, bool pressed);
	void ClearDigitalButtons();
	void ResetToNeutral();

	// Advance hardcoded pattern; call once per emulated frame before Apply.
	void OnEmulatedFrame();

	// Write pad 0 state into every registered pad interface (authoritative when active).
	void Apply(const std::list<CPadInterface*>& interfaces, uint8* ram);

	std::string DebugHud() const;
	const char* ModeName() const;

private:
	CPesPadInjection();

	static uint8 NormToAxis(float v);
	static const char* ModeNameFor(Mode mode);
	void SetStickNormLocked(PS2::CControllerInfo::BUTTON axisX, PS2::CControllerInfo::BUTTON axisY, float x, float y);

	mutable std::mutex m_mutex;
	Mode m_mode = Mode::Off;
	std::array<uint8, PS2::CControllerInfo::MAX_BUTTONS> m_axisBytes{};
	std::array<bool, PS2::CControllerInfo::MAX_BUTTONS> m_buttons{};
	uint64_t m_frame = 0;
};
