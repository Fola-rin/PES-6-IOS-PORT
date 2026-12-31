#include "PesPadInjection.h"
#include "string_format.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace
{
	constexpr uint8 AXIS_NEUTRAL = 0x7F;

	std::string ToLowerCopy(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
			return static_cast<char>(std::tolower(c));
		});
		return value;
	}
}

CPesPadInjection& CPesPadInjection::GetInstance()
{
	static CPesPadInjection instance;
	return instance;
}

CPesPadInjection::CPesPadInjection()
{
	ResetToNeutral();
}

void CPesPadInjection::ConfigureFromEnvironment()
{
	const char* value = std::getenv("PES_PAD_INJECT");
	if(value == nullptr || value[0] == '\0')
	{
		return;
	}
	SetModeFromString(value);
}

void CPesPadInjection::SetModeFromString(const std::string& value)
{
	auto lowered = ToLowerCopy(value);
	if(lowered == "0" || lowered == "off" || lowered == "false" || lowered == "none")
	{
		SetMode(Mode::Off);
	}
	else if(lowered == "pointer" || lowered == "mouse" || lowered == "trackpad")
	{
		SetMode(Mode::Pointer);
	}
	else
	{
		// "1", "on", "hardcoded", "test", or anything else → hardcoded proof
		SetMode(Mode::Hardcoded);
	}
}

CPesPadInjection::Mode CPesPadInjection::GetMode() const
{
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_mode;
}

void CPesPadInjection::SetMode(Mode mode)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_mode = mode;
	m_frame = 0;
	m_axisBytes.fill(AXIS_NEUTRAL);
	m_buttons.fill(false);
}

CPesPadInjection::Mode CPesPadInjection::CycleMode()
{
	std::lock_guard<std::mutex> lock(m_mutex);
	switch(m_mode)
	{
	case Mode::Off:
		m_mode = Mode::Hardcoded;
		break;
	case Mode::Hardcoded:
		m_mode = Mode::Pointer;
		break;
	case Mode::Pointer:
	default:
		m_mode = Mode::Off;
		break;
	}
	m_frame = 0;
	m_axisBytes.fill(AXIS_NEUTRAL);
	m_buttons.fill(false);
	return m_mode;
}

bool CPesPadInjection::IsActive() const
{
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_mode != Mode::Off;
}

uint8 CPesPadInjection::NormToAxis(float v)
{
	v = std::clamp(v, -1.0f, 1.0f);
	float scaled = ((v + 1.0f) * 0.5f) * 255.0f;
	return static_cast<uint8>(std::lround(scaled));
}

void CPesPadInjection::SetStickNormLocked(PS2::CControllerInfo::BUTTON axisX, PS2::CControllerInfo::BUTTON axisY, float x, float y)
{
	m_axisBytes[axisX] = NormToAxis(x);
	m_axisBytes[axisY] = NormToAxis(y);
}

void CPesPadInjection::SetLeftStickNorm(float x, float y)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	SetStickNormLocked(PS2::CControllerInfo::ANALOG_LEFT_X, PS2::CControllerInfo::ANALOG_LEFT_Y, x, y);
}

void CPesPadInjection::SetRightStickNorm(float x, float y)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	SetStickNormLocked(PS2::CControllerInfo::ANALOG_RIGHT_X, PS2::CControllerInfo::ANALOG_RIGHT_Y, x, y);
}

void CPesPadInjection::SetAxisByte(PS2::CControllerInfo::BUTTON axis, uint8 value)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_axisBytes[axis] = value;
}

void CPesPadInjection::SetButton(PS2::CControllerInfo::BUTTON button, bool pressed)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_buttons[button] = pressed;
}

void CPesPadInjection::ClearDigitalButtons()
{
	std::lock_guard<std::mutex> lock(m_mutex);
	for(unsigned int i = 0; i < PS2::CControllerInfo::MAX_BUTTONS; i++)
	{
		auto button = static_cast<PS2::CControllerInfo::BUTTON>(i);
		if(!PS2::CControllerInfo::IsAxis(button))
		{
			m_buttons[i] = false;
		}
	}
}

void CPesPadInjection::ResetToNeutral()
{
	std::lock_guard<std::mutex> lock(m_mutex);
	m_axisBytes.fill(AXIS_NEUTRAL);
	m_buttons.fill(false);
}

void CPesPadInjection::OnEmulatedFrame()
{
	std::lock_guard<std::mutex> lock(m_mutex);
	if(m_mode == Mode::Off)
	{
		return;
	}

	++m_frame;
	if(m_mode != Mode::Hardcoded)
	{
		return;
	}

	// Orbit left stick so a player visibly moves in-match without a physical pad.
	const float t = static_cast<float>(m_frame) * 0.04f;
	SetStickNormLocked(PS2::CControllerInfo::ANALOG_LEFT_X, PS2::CControllerInfo::ANALOG_LEFT_Y, std::cos(t), std::sin(t));

	// Quiet digital defaults, then pulse menu-friendly inputs on a slow cadence.
	for(unsigned int i = 0; i < PS2::CControllerInfo::MAX_BUTTONS; i++)
	{
		auto button = static_cast<PS2::CControllerInfo::BUTTON>(i);
		if(!PS2::CControllerInfo::IsAxis(button))
		{
			m_buttons[i] = false;
		}
	}

	const uint64_t phase = m_frame % 360;
	if(phase >= 180 && phase < 200)
	{
		m_buttons[PS2::CControllerInfo::DPAD_RIGHT] = true;
	}
	else if(phase >= 300 && phase < 315)
	{
		m_buttons[PS2::CControllerInfo::CROSS] = true;
	}
}

void CPesPadInjection::Apply(const std::list<CPadInterface*>& interfaces, uint8* ram)
{
	std::lock_guard<std::mutex> lock(m_mutex);
	if(m_mode == Mode::Off)
	{
		return;
	}

	for(auto* interface : interfaces)
	{
		for(unsigned int i = 0; i < PS2::CControllerInfo::MAX_BUTTONS; i++)
		{
			auto button = static_cast<PS2::CControllerInfo::BUTTON>(i);
			if(PS2::CControllerInfo::IsAxis(button))
			{
				interface->SetAxisState(0, button, m_axisBytes[i], ram);
			}
			else
			{
				interface->SetButtonState(0, button, m_buttons[i], ram);
			}
		}
	}
}

const char* CPesPadInjection::ModeNameFor(Mode mode)
{
	switch(mode)
	{
	case Mode::Hardcoded:
		return "hardcoded";
	case Mode::Pointer:
		return "pointer";
	case Mode::Off:
	default:
		return "off";
	}
}

const char* CPesPadInjection::ModeName() const
{
	std::lock_guard<std::mutex> lock(m_mutex);
	return ModeNameFor(m_mode);
}

std::string CPesPadInjection::DebugHud() const
{
	std::lock_guard<std::mutex> lock(m_mutex);
	if(m_mode == Mode::Off)
	{
		return "pad-inject: off (Ctrl+Shift+I / Fn+F9)";
	}

	auto pressed = [&](PS2::CControllerInfo::BUTTON b) -> char {
		return m_buttons[b] ? '1' : '0';
	};

	return string_format(
	    "pad-inject:%s LX:%02X LY:%02X RX:%02X RY:%02X R1:%c ×%c ○%c □%c △%c →%c f:%llu",
	    ModeNameFor(m_mode),
	    m_axisBytes[PS2::CControllerInfo::ANALOG_LEFT_X],
	    m_axisBytes[PS2::CControllerInfo::ANALOG_LEFT_Y],
	    m_axisBytes[PS2::CControllerInfo::ANALOG_RIGHT_X],
	    m_axisBytes[PS2::CControllerInfo::ANALOG_RIGHT_Y],
	    pressed(PS2::CControllerInfo::R1),
	    pressed(PS2::CControllerInfo::CROSS),
	    pressed(PS2::CControllerInfo::CIRCLE),
	    pressed(PS2::CControllerInfo::SQUARE),
	    pressed(PS2::CControllerInfo::TRIANGLE),
	    pressed(PS2::CControllerInfo::DPAD_RIGHT),
	    static_cast<unsigned long long>(m_frame));
}
