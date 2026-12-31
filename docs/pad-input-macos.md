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

### Enable (foolproof)

Run the **binary** (not double-clicking `Play.app` alone — that skips args/env):

```bash
cd ~/Documents/fun_projects/PES-6-IOS-PORT
PLAY=./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play

# Rebuild applies the overlay
bash scripts/build-play-macos.sh

# Boot PES with injection already ON
PES_PAD_INJECT=hardcoded \
"$PLAY" --pes-pad-inject hardcoded --disc "$HOME/Documents/PES2009EU.iso"
```

**What you should see immediately (before / as the game boots):**

1. Terminal prints: `[PES] pad-inject:hardcoded LX:…`
2. Window title includes `pad-inject:hardcoded` (also after the game name appears)
3. Status bar (bottom) has a dedicated `pad-inject:…` label — always visible in windowed mode
4. The shell **does not** return until you quit Play (if it returns instantly, the window may have been closed, or you used `open` which always returns)

**Toggle live (do not rely on bare F9 on MacBooks):**

| Input | Action |
|-------|--------|
| **Ctrl+Shift+I** | Cycle off → hardcoded → pointer (works in fullscreen) |
| Options → Cycle PES Pad Inject | Same |
| Fn+F9 | Same (plain F9 is often Mission Control) |

When you toggle, status bar unhides briefly, title updates, and terminal prints another `[PES] …` line.

### Modes

| Mode | Behavior |
|------|----------|
| `hardcoded` | Left stick orbits; slow `DPAD_RIGHT` / `CROSS` pulses for menu smoke |
| `pointer` | Floating left stick + auto-sprint; right-half **contextual** action zones (Attack/Defend); Shoot hold/flick; Match or BaL profile |
| `off` | Stock Play! bindings / HID only |

### Pointer floating stick + contextual actions

See [`touch-pointer-design.md`](touch-pointer-design.md) for the full map. Short version:

1. `PES_PAD_INJECT=pointer` (or cycle to `pointer` with **Ctrl+Shift+I**)
2. Press+drag on the **left half** — stick + auto-sprint (hysteresis / optional lock)
3. **Right half** hit zones: Attack Pass/Through/Shoot/Cross or Defend Press/Tackle/Switch/Keeper
4. Right-click or **F5** toggles Attack/Defend; **F6** / `--pes-pad-profile bal` selects Become a Legend (no Switch; + Call for Pass)
5. Hold **Shoot** = Square charge; flick up/sideways on release → `chip:TODO` / `finesse:TODO`
6. Top-right **Pause** / **Menu** (START / SELECT); middle-click = Pause

### Extra keys (while injection active)

| Key | Action |
|-----|--------|
| F5 / Ctrl+Shift+A | Toggle Attack/Defend |
| F6 / Ctrl+Shift+P | Toggle Match/BaL profile |
| F7 | Toggle sprint lock (pointer mode) |
| 1–5 | Face / contextual helpers (see touch-pointer-design) |
| F10 | CROSS |
| F11 | CIRCLE |
| F8 | START (Pause) |
| Arrow keys | D-pad |

### Debug HUD

- Dedicated status-bar label (always shows current mode, including `off`)
- Pointer mode appends `match|bal` / `attack|defend`, stick magnitude, R1, sprint, and `act:…`
- Stick chrome + action-pad chrome widgets
- Left status message + window title updated on toggle / boot
- `f:` advances once the VM is running emulated frames (proves once-per-frame apply)

Fullscreen hides the status bar in stock Play!; **Ctrl+Shift+I** still works and forces the bar to show briefly + updates the title.

### Exit criterion

Player moves in a match, or menus respond to pulsed D-pad / CROSS (or pointer / F-keys), with no physical DualShock.

## Controller Manager

`MainWindow::on_actionController_Manager_triggered` opens `ControllerConfigDialog` with the live `CInputBindingManager` — still useful with a real PS4 pad when injection is off.
