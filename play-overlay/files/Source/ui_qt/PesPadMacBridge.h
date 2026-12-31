#pragma once

#include <QString>
#include <QtGlobal>

class QKeyEvent;
class QLabel;
class QMouseEvent;
class QWidget;

// Mac helpers: env/CLI bootstrap, hotkeys, floating stick, contextual actions → virtual DualShock.
namespace PesPadMacBridge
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

	void BootstrapFromEnvironment();
	void ApplyCliMode(const QString& mode);
	void ApplyCliProfile(const QString& profile);

	// F9 (often needs Fn on Mac) or Ctrl+Shift+I — cycles off → hardcoded → pointer.
	bool IsCycleHotkey(const QKeyEvent* event);
	bool CycleMode();
	bool CycleProfile();
	bool CycleActionContext();

	Profile GetProfile();
	ActionContext GetActionContext();
	const char* ProfileName();
	const char* ActionContextName();

	// Returns true when the event was consumed by the injection layer.
	bool HandleKeyPress(QKeyEvent* event);
	bool HandleKeyRelease(QKeyEvent* event);
	bool HandleMouseMove(QMouseEvent* event);
	bool HandleMousePress(QMouseEvent* event, qreal viewportWidth, qreal viewportHeight = 0);
	bool HandleMouseRelease(QMouseEvent* event);

	// Stick deflection (-1..1) after deadzone; zero when inactive.
	void CurrentStickNorm(float& outX, float& outY);
	float CurrentStickMagnitude();
	bool IsStickActive();
	bool IsSprintHeld();
	bool IsSprintLocked();
	// "off" | "auto" | "lock"
	const char* SprintStateName();

	// Last face/contextual action label for HUD (e.g. "Pass", "Shoot", "chip:TODO").
	const char* LastActionName();

	QString HudText();
	// Immediate feedback: window title, status message, stderr (works when status bar is hidden).
	void AnnounceMode(QWidget* host, QLabel* msgLabel = nullptr, QLabel* padLabel = nullptr);

	// Optional status-bar stick chrome (48×48). Call once from MainWindow setup.
	QLabel* EnsureStickVizLabel(QWidget* parent);
	void RefreshStickViz(QLabel* stickLabel);

	// Optional status-bar action-pad chrome (72×72). Call once from MainWindow setup.
	QLabel* EnsureActionVizLabel(QWidget* parent);
	void RefreshActionViz(QLabel* actionLabel);
}
