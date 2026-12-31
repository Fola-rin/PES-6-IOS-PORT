# Play! pad input path (macOS)

Short map of where DualShock 2 state is produced and consumed. Do not invent a parallel IOP pad; inject into this path once per emulated frame.

## Frame path (high level)

```text
Hardware / UI providers
  CInputProviderMacOsHid   (IOKit HID — DS3/DS4/DualSense)
  CInputProviderQtKey
  CInputProviderQtMouse
  CPesPadInjection         (PES overlay — virtual DS2; optional)
        │  OnInput(BINDINGTARGET, value)  /  Apply()
        ▼
CInputBindingManager       (profile bindings → PS2 buttons/axes)
        │
        ▼
CPH_GenericInput::Update(uint8* ram)   ← PadHandler per-frame update
        │  SetButtonState / SetAxisState on each CPadInterface
        │  then, if injection active: OnEmulatedFrame + Apply (pad 0)
        ▼
CPadInterface listeners (SIO2 / padman side)
```

## Key files

| Location | Role |
|----------|------|
| `vendor/Play-/Source/ui_qt/mainwindow.cpp` | Creates `CPH_GenericInput`, loads pad1 profile, registers Mac HID / Qt key / Qt mouse; overlay hooks keys/mouse |
| `vendor/Play-/Source/ui_qt/macos/InputProviderMacOsHid.*` | macOS controller reports |
| `vendor/Play-/Source/input/PH_GenericInput.*` | Binding walk → `CPadInterface`; PES overlay calls injection here |
| `play-overlay/files/Source/input/PesPadInjection.*` | Virtual DualShock 2 state (authoritative for pad 0 when enabled) |
| `play-overlay/files/Source/ui_qt/PesPadMacBridge.*` | Env/CLI, F-keys, pointer → injection state |
| `scripts/apply-play-overlay.sh` | Copies overlay into `vendor/Play-` (also from `build-play-macos.sh`) |

Upstream sources live under `vendor/Play-/Source` after `bash scripts/fetch-play.sh`. The PES overlay is **not** upstream — it is re-applied on each Mac build.

## Buttons / axes

`PS2::CControllerInfo::BUTTON` in `ControllerInfo.h`:

- Axes: `ANALOG_LEFT_X/Y`, `ANALOG_RIGHT_X/Y` (0x00–0xFF, neutral `0x7F`)
- D-pad, `SELECT`/`START`, face (`SQUARE`/`TRIANGLE`/`CIRCLE`/`CROSS`), `L1`–`L3`, `R1`–`R3`

## Injection (Mac proof)

Preferred path is implemented: shared `CPesPadInjection` state written from `CPH_GenericInput::Update` **once per emulated frame** after the normal binding walk. When active, injection overwrites pad 0 (proof is authoritative; physical pad still works when mode is `off`).

Mac Qt UI has **no** stock DualShock on-screen overlay to hide. (iOS `VirtualPadView` is a later concern.)

### Enable

```bash
# Env (picked up at launch)
PES_PAD_INJECT=hardcoded   # or: 1 | on | pointer | mouse | off

# CLI (overrides env when set)
./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play \
  --pes-pad-inject hardcoded

# Or toggle live: F9 cycles off → hardcoded → pointer → off
```

### Modes

| Mode | Behavior |
|------|----------|
| `hardcoded` | Left stick orbits; slow `DPAD_RIGHT` / `CROSS` pulses for menu smoke |
| `pointer` | Left-half drag = left stick; right-half click = CROSS; right-click = CIRCLE; middle = SQUARE |
| `off` | Stock Play! bindings / HID only |

### Extra keys (while injection active)

| Key | Action |
|-----|--------|
| F9 | Cycle mode |
| F10 | CROSS |
| F11 | CIRCLE |
| F8 | START |
| Arrow keys | D-pad |

### Debug HUD

When injection is active, the status message bar shows axes/buttons/frame counter, e.g. `pad-inject:hardcoded LX:.. LY:.. f:1234`. The `f:` value advancing proves once-per-emulated-frame updates without a disc.

### In-game verify (local ISO)

```bash
PES_PAD_INJECT=hardcoded \
./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play \
  --disc "$PWD/local/iso/pes-2009.iso"
```

Exit criterion: player moves in a match, or menus respond to pulsed D-pad / CROSS (or pointer / F-keys), with no physical DualShock.

## Controller Manager

`MainWindow::on_actionController_Manager_triggered` opens `ControllerConfigDialog` with the live `CInputBindingManager` — still useful with a real PS4 pad when injection is off.
