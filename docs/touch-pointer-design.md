# Mouse / trackpad → touch layer (Mac)

Shared touch-input model between Mac pointer testing and future iOS touches.

## Goal

Prove floating stick, auto-sprint hysteresis, contextual buttons, shoot flicks, and Become a Legend layout on Mac **before** iOS UI work. Injection into Play! is live — see [`pad-input-macos.md`](pad-input-macos.md).

## Enable

```bash
cd ~/Documents/fun_projects/PES-6-IOS-PORT
bash scripts/build-play-macos.sh
PLAY=./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play

PES_PAD_INJECT=pointer \
"$PLAY" --pes-pad-inject pointer --disc "$HOME/Documents/PES2009EU.iso"

# Become a Legend profile (edge / lower-right layout):
PES_PAD_INJECT=pointer PES_PAD_PROFILE=bal \
"$PLAY" --pes-pad-inject pointer --pes-pad-profile bal --disc "$HOME/Documents/PES2009EU.iso"
```

Or boot any mode and press **Ctrl+Shift+I** until the HUD shows `pad-inject:pointer`.

## Floating stick + sprint (left half)

| Pointer event | Virtual pad |
|---------------|-------------|
| Left-half press | Floating stick **appears at contact** (origin = press point) |
| Left-half drag | Left stick deflection from drag vs origin (~96px radius, circular clamp) |
| Inside deadzone (~0.12) | Stick recentered (no crawl) |
| Past sprint on (~0.75) | Auto-hold **R1** (hysteresis: stays until mag &lt; ~0.65) |
| Double-tap left half | Toggle **sprint lock** (R1 stays until unlocked) |
| Left-half release | Stick recenter; R1 clears unless locked |
| F7 | Toggle sprint lock (debug) |

## Contextual actions (right half)

Hit-tested circular zones (status-bar action chrome mirrors the diamond). Possession is unknown without game memory — toggle Attack/Defend manually.

| Control | How |
|---------|-----|
| Attack / Defend | Right-click, bottom-right **A/D** zone, **F5**, or **Ctrl+Shift+A** |
| Match / BaL profile | **F6** or **Ctrl+Shift+P** (or `PES_PAD_PROFILE` / `--pes-pad-profile`) |
| Pause | Top-right **Pause** zone, middle-click, or **F8** → `START` |
| Menu | Top-right **Menu** zone → `SELECT` |

### Match — Attack

| Zone | Pad | Notes |
|------|-----|-------|
| Pass | CROSS | Tap |
| Through | TRIANGLE | Tap |
| Shoot | SQUARE | **Hold** = charge; release clears Square |
| Cross | CIRCLE | Tap / long |

### Match — Defend (provisional TODOs)

| Zone | Pad (provisional) | Status |
|------|-------------------|--------|
| Press | CROSS | TODO confirm in-game |
| Tackle | CIRCLE | TODO confirm in-game |
| Switch | TRIANGLE | TODO confirm in-game |
| Keeper Rush | R2 | TODO confirm in-game |

### BaL profile (`pes-2009-bal`)

Same stick + sprint + shoot flicks. Layout cluster sits **lower-right / edges** so the vertical BaL camera keeps player + ball visible in the center.

| Difference | Detail |
|------------|--------|
| No Switch Player | Dropped (one controlled player) |
| Call for Pass | Extra zone → **R2** (TODO until pad-confirmed) |
| Attack diamond | Pass / Through / Shoot / Cross + CallPass |
| Defend diamond | Press / Tackle / CallPass / Keeper (Keeper provisional TRIANGLE so it does not collide with CallPass R2) |

### Shoot flicks

| Gesture on Shoot release | HUD | Pad combo |
|--------------------------|-----|-----------|
| Hold then release (no flick) | `act:Shoot` | Clear Square (charged shot) |
| Flick **up** within ~80 ms window | `act:chip:TODO` | Config TODO — not invented |
| Flick **sideways** | `act:finesse:TODO` | Config TODO — not invented |

### Keyboard helpers (pointer mode)

| Key | Action |
|-----|--------|
| 1 | Pass / Press |
| 2 | Through / Switch (or CallPass on BaL defend) |
| 3 | Shoot / Tackle |
| 4 | Cross / Keeper |
| 5 | Call for Pass (BaL) |

## HUD

```text
pad-inject:pointer … | match/attack stick:0.82 R1:1 sprint:auto act:Pass
```

Status bar also shows stick chrome + a small action-pad diagram (ATK/DEF + diamond).

## Env / CLI overrides

| Variable / flag | Default | Meaning |
|-----------------|---------|---------|
| `PES_PAD_INJECT` / `--pes-pad-inject` | — | `pointer` / `hardcoded` / `off` |
| `PES_PAD_PROFILE` / `--pes-pad-profile` | `match` | `match` or `bal` |
| `PES_PAD_CONTEXT` | `attack` | Initial `attack` or `defend` |
| `PES_STICK_RADIUS_PX` | `96` | Full deflection drag distance |
| `PES_STICK_DEADZONE` | `0.12` | Normalized deadzone |
| `PES_SPRINT_ON` / `PES_SPRINT_OFF` | `0.75` / `0.65` | Auto R1 hysteresis |
| `PES_FLICK_WINDOW_MS` | `80` | Shoot flick sample window |
| `PES_FLICK_MIN_PX` | `28` | Min travel to count as flick |
| `PES_ACTION_RADIUS` | `0.055` | Action hit radius vs min(viewport) |

Defaults match `configs/pes-2009.json` / `configs/pes-2009-bal.json`.

## Latency

Push pad state once per emulated frame into `CPH_GenericInput` — no extra queued frame of lag.

## Out of scope here

- Full settings UI / remappers (later)
- Changing Play! HID code
- iOS hit-testing
- Inventing unconfirmed chip / finesse / keeper chords
