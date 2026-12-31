# Mouse / trackpad → touch layer (Mac)

Shared touch-input model between Mac pointer testing and future iOS touches.

## Goal

Prove floating stick, auto-sprint hysteresis, contextual buttons, and shoot flicks on Mac **before** iOS UI work. Injection into Play! is live — see [`pad-input-macos.md`](pad-input-macos.md).

## Enable pointer / floating stick

```bash
cd ~/Documents/fun_projects/PES-6-IOS-PORT
bash scripts/build-play-macos.sh
PLAY=./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play

PES_PAD_INJECT=pointer \
"$PLAY" --pes-pad-inject pointer --disc "$HOME/Documents/PES2009EU.iso"
```

Or boot any mode and press **Ctrl+Shift+I** until the HUD shows `pad-inject:pointer`.

## Floating stick + sprint (pointer mode)

| Pointer event | Virtual pad |
|---------------|-------------|
| Left-half press | Floating stick **appears at contact** (origin = press point) |
| Left-half drag | Left stick deflection from drag vs origin (~96px radius, circular clamp) |
| Inside deadzone (~0.12) | Stick recentered (no crawl) |
| Past sprint on (~0.75) | Auto-hold **R1** (hysteresis: stays until mag &lt; ~0.65) |
| Double-tap left half | Toggle **sprint lock** (R1 stays until unlocked) |
| Left-half release | Stick recenter; R1 clears unless locked |
| Right-half left-click | CROSS while held |
| Right-click | CIRCLE |
| Middle-click | SQUARE |
| F7 | Toggle sprint lock (debug) |

State is published through `CPesPadInjection` once per emulated frame (`CPH_GenericInput::Update`).

### HUD

Status bar shows stick magnitude, R1, and sprint state (`off` / `auto` / `lock`), plus a small stick chrome widget (green = auto sprint, amber = locked).

Example:

```text
pad-inject:pointer LX:C0 LY:7F … R1:1 … | stick:0.82 R1:1 sprint:auto dz:0.12 on:0.75/off:0.65
```

### Env overrides (optional)

| Variable | Default | Meaning |
|----------|---------|---------|
| `PES_PAD_INJECT` | — | `pointer` / `hardcoded` / `off` |
| `PES_STICK_RADIUS_PX` | `96` | Drag distance for full deflection |
| `PES_STICK_DEADZONE` | `0.12` | Normalized deadzone |
| `PES_SPRINT_ON` | `0.75` | Mag to engage auto R1 |
| `PES_SPRINT_OFF` | `0.65` | Mag to release auto R1 |
| `PES_SPRINT_DOUBLE_TAP` | `1` | Enable double-tap lock |
| `PES_SPRINT_DOUBLE_TAP_MS` | `320` | Double-tap window |

Defaults match `configs/pes-2009.json` → `movement`.

## Future mapping (still next)

| Pointer event | Touch-layer meaning |
|---------------|---------------------|
| Right-half tap / hold / flick | Contextual face actions (Pass / Through / Shoot / Cross, or defend set) |
| Hold on Shoot + release / flick | Charge `SQUARE`; flick up → chip; flick sideways → finesse |

Play!’s `CInputProviderQtMouse` only exposes **mouse buttons** as binding targets — not cursor position as an analog stick. Keep using `CPesPadInjection` / `PesPadMacBridge`.

## Latency

Push pad state once per emulated frame into `CPH_GenericInput` — no extra queued frame of lag.

## Out of scope here

- Full contextual face-button chrome
- Changing Play! HID code
- iOS hit-testing
