# Play! pad input path (macOS) — Phase 2 notes

Short map of where DualShock 2 state is produced and consumed. Do not invent a parallel IOP pad; inject into this path once per emulated frame.

## Frame path (high level)

```text
Hardware / UI providers
  CInputProviderMacOsHid   (IOKit HID — DS3/DS4/DualSense)
  CInputProviderQtKey
  CInputProviderQtMouse
        │  OnInput(BINDINGTARGET, value)
        ▼
CInputBindingManager       (profile bindings → PS2 buttons/axes)
        │
        ▼
CPH_GenericInput::Update(uint8* ram)   ← PadHandler per-frame update
        │  SetButtonState / SetAxisState on each CPadInterface
        ▼
CPadInterface listeners (SIO2 / padman side)
```

## Key files (under `vendor/Play-/Source`)

| File | Role |
|------|------|
| `ui_qt/mainwindow.cpp` | Creates `CPH_GenericInput`, loads pad1 profile, `RegisterInputProvider` for Mac HID / Qt key / Qt mouse |
| `ui_qt/macos/InputProviderMacOsHid.{h,cpp}` | macOS controller reports (includes PS4Btn layout) |
| `ui_qt/InputProviderQtMouse.{h,cpp}` | Mouse button → binding targets (not pointer position as stick) |
| `ui_qt/InputProviderQtKey.{h,cpp}` | Keyboard bindings |
| `input/PH_GenericInput.{h,cpp}` | `Update(ram)` walks bindings → `CPadInterface` |
| `input/InputBindingManager.{h,cpp}` | Binding profiles, provider registration |
| `input/InputProvider.h` | `CInputProvider`, `BINDINGTARGET`, `OnInput` signal |
| `PadHandler.h` / `PadInterface.h` | Handler + listener interface |
| `ControllerInfo.h` | `PS2::CControllerInfo::BUTTON` enum (sticks, face, shoulders, …) |
| `VirtualPad.{h,cpp}` | Layout metadata for on-screen pads (iOS/Android-oriented items) |
| `ui_ios/VirtualPad*.{h,mm}` | Existing iOS virtual pad UI (reference for Phase 6; Mac Phase 2 should still target the shared pad path above) |

## Buttons / axes enum

`PS2::CControllerInfo::BUTTON` in `ControllerInfo.h`:

- Axes: `ANALOG_LEFT_X/Y`, `ANALOG_RIGHT_X/Y` (0x00–0xFF, neutral `0x7F`)
- D-pad, `SELECT`/`START`, face (`SQUARE`/`TRIANGLE`/`CIRCLE`/`CROSS`), `L1`–`L3`, `R1`–`R3`

## Phase 2 injection options (pick smallest)

1. **Preferred for touch layer:** custom `CInputProvider` (or direct writes into `CInputBindingManager` / synthetic bindings) that publishes stick/button values each frame — same path as HID.
2. **Hardcoded proof:** in `CPH_GenericInput::Update`, temporarily force known `SetAxisState` / `SetButtonState` values before/after binding walk to prove control.
3. **Avoid:** patching game memory or IOP padman packets unless the provider path is insufficient.

Suppress stock on-screen overlay later (iOS `VirtualPadView`); on Mac Qt UI there is no full touch overlay — mouse/trackpad will feed our layer, not Play!’s virtual pad layout.

## Controller Manager

`MainWindow::on_actionController_Manager_triggered` opens `ControllerConfigDialog` with the live `CInputBindingManager` and Qt key/mouse providers — useful while discovering PES 2009 combos with a PS4 pad.
