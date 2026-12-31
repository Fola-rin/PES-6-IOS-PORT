#include "PesPadMacBridge.h"
#include "input/PesPadInjection.h"

#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QStatusBar>
#include <QtGlobal>
#include <algorithm>
#include <cmath>
#include <cstdio>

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

	bool g_stickDragging = false;
	QPointF g_stickOrigin;
	constexpr float kStickRadiusPx = 72.0f;

	float ClampNorm(float v)
	{
		return std::clamp(v, -1.0f, 1.0f);
	}

	void ApplyStickFromPoint(const QPointF& pos)
	{
		const float dx = static_cast<float>(pos.x() - g_stickOrigin.x());
		const float dy = static_cast<float>(pos.y() - g_stickOrigin.y());
		float x = ClampNorm(dx / kStickRadiusPx);
		float y = ClampNorm(dy / kStickRadiusPx);
		const float mag = std::sqrt(x * x + y * y);
		if(mag > 1.0f)
		{
			x /= mag;
			y /= mag;
		}
		CPesPadInjection::GetInstance().SetLeftStickNorm(x, y);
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
	g_stickDragging = false;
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
			g_stickDragging = true;
			g_stickOrigin = pos;
			inject.SetLeftStickNorm(0.0f, 0.0f);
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
			g_stickDragging = false;
			inject.SetLeftStickNorm(0.0f, 0.0f);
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

QString PesPadMacBridge::HudText()
{
	return QString::fromStdString(CPesPadInjection::GetInstance().DebugHud());
}

void PesPadMacBridge::AnnounceMode(QWidget* host, QLabel* msgLabel, QLabel* padLabel)
{
	const QString hud = HudText();
	std::fprintf(stderr, "[PES] %s\n", hud.toUtf8().constData());
	std::fflush(stderr);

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
