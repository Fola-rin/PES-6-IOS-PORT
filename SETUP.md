# SETUP — macOS

Private hobby setup. No asset download links. You supply your own PES 2009 disc image.

## Prerequisites (Apple Silicon Mac)

Verified on: **MacBook Pro, Apple M5, 16 GB, macOS 27 / Xcode 27**.

Use the **arm64 Homebrew** at `/opt/homebrew` (not the Intel `/usr/local` brew if both exist):

```bash
arch -arm64 /opt/homebrew/bin/brew install cmake ninja qt openal-soft
```

Notes from this machine:

- `/usr/local` Homebrew may refuse installs when Command Line Tools lag the OS; `/opt/homebrew` worked.
- Play! macOS UI needs **Qt 6** (`brew install qt` pulls qtbase and friends).
- System `OpenAL.framework` is enough; `openal-soft` is optional.

## Clone

```bash
git clone https://github.com/Fola-rin/PES-6-IOS-PORT.git
cd PES-6-IOS-PORT
bash scripts/fetch-play.sh
```

Pinned Play! revision is in `scripts/play-pin.txt` (built against `fcca0c4a`).

## Build Play! (macOS Release)

```bash
bash scripts/fetch-play.sh          # once, or when the pin changes
bash scripts/build-play-macos.sh
```

What the script does:

1. Expects `vendor/Play-` from `bash scripts/fetch-play.sh`
2. Applies the PES pad-injection overlay (`bash scripts/apply-play-overlay.sh`)
3. Configures Ninja Release under `vendor/Play-/build_cmake/build/macos-ninja`
4. Sets `CMAKE_PREFIX_PATH` to Homebrew Qt (`qtbase`)
5. Sets `CMAKE_OSX_DEPLOYMENT_TARGET=14.0` (Homebrew Qt is built for ≥14.4)
6. Passes `-DCMAKE_EXE_LINKER_FLAGS="-framework QuartzCore"` — required because upstream only links QuartzCore when Vulkan is enabled, but `LayerFromView.mm` always references `CAMetalLayer`

Output binary:

```text
vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app
```

Smoke check:

```bash
./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play --help
```

### Known build notes

| Issue | Mitigation |
|-------|------------|
| Missing `CAMetalLayer` / QuartzCore at link | Script adds `-framework QuartzCore` |
| Qt dylib built for macOS 14.4 vs older deployment target | Script sets deployment target `14.0` |
| Vulkan / MoltenVK not found | OpenGL path is used; fine for Phase 1 |
| libc++ “platform no longer supported” warnings | Noise on bleeding-edge macOS/Xcode; did not block the build |

## Local PES 2009 ISO (never commit)

1. Create a disc image of **your** PES 2009 (PS2, PAL) disc with Disk Utility or equivalent — keep it on this Mac only.
2. Place it here (path is gitignored):

```text
local/iso/pes-2009.iso
```

Suggested name only — any filename under `local/iso/` is fine.

3. Boot with Play!:

```bash
PLAY=./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play
"$PLAY" --disc "$PWD/local/iso/pes-2009.iso"
```

Or open `Play.app` and add the image through the UI.

Play! does **not** use an external PS2 BIOS. Do not add BIOS files to the repo; `local/bios/` is reserved/ignored only for hygiene.

## Controllers

On macOS, Play! registers:

- `CInputProviderMacOsHid` — IOKit HID (DualShock 3/4, DualSense report paths)
- `CInputProviderQtKey` — keyboard
- `CInputProviderQtMouse` — mouse buttons
- `CPesPadInjection` — PES overlay virtual DualShock 2 (optional; see below)

Wiring lives in `vendor/Play-/Source/ui_qt/mainwindow.cpp` (creates `CPH_GenericInput`, loads pad profile, registers providers).

**Physical pad:** connect a **PS4 DualShock** over USB or Bluetooth, open **Controller Manager**, map / verify while in a match. Record PES 2009 combos; leave unconfirmed ones as `TODO` in `configs/`.

### Virtual pad injection (no DualShock)

```bash
PLAY=./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play

# Hardcoded orbit proof
PES_PAD_INJECT=hardcoded \
"$PLAY" --pes-pad-inject hardcoded --disc "$HOME/Documents/PES2009EU.iso"

# Floating stick + auto-sprint (mouse/trackpad)
PES_PAD_INJECT=pointer \
"$PLAY" --pes-pad-inject pointer --disc "$HOME/Documents/PES2009EU.iso"
```

Use the **binary** path (shell stays busy until you quit). Expect `[PES] pad-inject:…` on stderr plus a status-bar HUD.

Live toggle: **Ctrl+Shift+I** (or Options → Cycle PES Pad Inject). Bare **F9** is unreliable on MacBooks (Mission Control / needs Fn).

**Pointer quick check:** left-half drag moves the player; drag out far enough and the HUD shows `sprint:auto` / `R1:1`; double-tap left half (or F7) for `sprint:lock`.

Full notes: [`docs/pad-input-macos.md`](docs/pad-input-macos.md). Pointer + sprint: [`docs/touch-pointer-design.md`](docs/touch-pointer-design.md).

## Config stubs

| File | Profile |
|------|---------|
| `configs/pes-2009.json` | Match controls |
| `configs/pes-2009-bal.json` | Become a Legend |

Chip / finesse / call-for-pass combos are explicitly marked `TODO` until confirmed in-game with a pad.

## What is out of scope here

- iOS build / sideload / JIT
- Contextual face-button chrome (Pass / Shoot / etc. — next)
- ARMSX2
- Downloading or committing any game media
- App Store / analytics / distribution tooling

## When the ISO is on this Mac

1. Put the image in `local/iso/`
2. Launch with `--disc` as above
3. Confirm boot; with `PES_PAD_INJECT=hardcoded` or `pointer`, confirm player/menu input without a DualShock
4. Fill TODO combos in `configs/`
