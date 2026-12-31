#pragma once

#include <QString>
#include <QtGlobal>

class QKeyEvent;
class QMouseEvent;

// Mac helpers: env/CLI bootstrap, F-keys, pointer → virtual DualShock state.
namespace PesPadMacBridge
{
	void BootstrapFromEnvironment();
	void ApplyCliMode(const QString& mode);

	// Returns true when the event was consumed by the injection layer.
	bool HandleKeyPress(QKeyEvent* event);
	bool HandleKeyRelease(QKeyEvent* event);
	bool HandleMouseMove(QMouseEvent* event);
	bool HandleMousePress(QMouseEvent* event, qreal viewportWidth);
	bool HandleMouseRelease(QMouseEvent* event);

	QString HudText();
}
