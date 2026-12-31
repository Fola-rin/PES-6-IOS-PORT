#pragma once

#include <QString>
#include <QtGlobal>

class QKeyEvent;
class QLabel;
class QMouseEvent;
class QWidget;

// Mac helpers: env/CLI bootstrap, hotkeys, floating stick → virtual DualShock state.
namespace PesPadMacBridge
{
	void BootstrapFromEnvironment();
	void ApplyCliMode(const QString& mode);

	// F9 (often needs Fn on Mac) or Ctrl+Shift+I — cycles off → hardcoded → pointer.
	bool IsCycleHotkey(const QKeyEvent* event);
	bool CycleMode();

	// Returns true when the event was consumed by the injection layer.
	bool HandleKeyPress(QKeyEvent* event);
	bool HandleKeyRelease(QKeyEvent* event);
	bool HandleMouseMove(QMouseEvent* event);
	bool HandleMousePress(QMouseEvent* event, qreal viewportWidth);
	bool HandleMouseRelease(QMouseEvent* event);

	// Stick deflection (-1..1) after deadzone; zero when inactive.
	void CurrentStickNorm(float& outX, float& outY);
	float CurrentStickMagnitude();
	bool IsStickActive();
	bool IsSprintHeld();
	bool IsSprintLocked();
	// "off" | "auto" | "lock"
	const char* SprintStateName();

	QString HudText();
	// Immediate feedback: window title, status message, stderr (works when status bar is hidden).
	void AnnounceMode(QWidget* host, QLabel* msgLabel = nullptr, QLabel* padLabel = nullptr);

	// Optional status-bar stick chrome (48×48). Call once from MainWindow setup.
	QLabel* EnsureStickVizLabel(QWidget* parent);
	void RefreshStickViz(QLabel* stickLabel);
}
