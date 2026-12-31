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

# Floating stick + contextual actions (mouse/trackpad)
PES_PAD_INJECT=pointer \
"$PLAY" --pes-pad-inject pointer --disc "$HOME/Documents/PES2009EU.iso"

# Become a Legend profile (edge layout + Call for Pass)
PES_PAD_INJECT=pointer PES_PAD_PROFILE=bal \
"$PLAY" --pes-pad-inject pointer --pes-pad-profile bal --disc "$HOME/Documents/PES2009EU.iso"
```

Use the **binary** path (shell stays busy until you quit). Expect `[PES] pad-inject:…` on stderr plus a status-bar HUD.

Live toggle: **Ctrl+Shift+I** (or Options → Cycle PES Pad Inject). Bare **F9** is unreliable on MacBooks (Mission Control / needs Fn).

**Pointer quick check:**

1. Left-half drag moves the player; far enough → `sprint:auto` / `R1:1`; double-tap / F7 → `sprint:lock`
2. Right-half zones: Pass / Through / Shoot / Cross (Attack). Right-click or F5 → Defend set
3. Hold Shoot → Square charge; flick up/side on release → HUD `chip:TODO` / `finesse:TODO`
4. F6 or `--pes-pad-profile bal` → BaL (no Switch; Call for Pass; lower-right layout)
5. Top-right Pause/Menu; middle-click = Pause

Full notes: [`docs/pad-input-macos.md`](docs/pad-input-macos.md). Bindings: [`docs/touch-pointer-design.md`](docs/touch-pointer-design.md).

## Config stubs

| File | Profile |
|------|---------|
| `configs/pes-2009.json` | Match controls |
| `configs/pes-2009-bal.json` | Become a Legend |

Chip / finesse / call-for-pass / defend combos stay `TODO` until confirmed in-game with a pad. Mac pointer uses provisional defend face buttons so hit zones are testable.

## What is out of scope here (still)

- Full settings screen / remappers (Mac polish — later)
- ARMSX2 (needs a BIOS; not used)
- Downloading or committing any game media
- App Store / analytics / distribution tooling

## When the ISO is on this Mac

1. Put the image in `local/iso/`
2. Launch with `--disc` as above
3. Confirm boot; with `PES_PAD_INJECT=hardcoded` or `pointer`, confirm player/menu input without a DualShock
4. Fill TODO combos in `configs/`

---

# SETUP — iOS (sideload)

Private hobby install only. Personal Apple Development team + optional SideStore. **No App Store.**

Play! **requires JIT** on device. Without it the emulator crashes when a game starts. Upstream already shows a **“JIT unavailable”** warning before boot — take it seriously.

## Prerequisites

- Apple Silicon Mac with **Xcode** (verified: Xcode 27 / iOS SDK 27)
- iPhone on a recent iOS (device OpenGL ES 3)
- Signed in to Xcode with your Apple ID (personal team is enough for 7-day free signing)
- Your PES 2009 ISO **on this Mac** (e.g. `~/Documents/PES2009EU.iso`) — never commit it

Default signing used by the build script (override with env):

| Env | Default on this Mac |
|-----|---------------------|
| `DEVELOPMENT_TEAM` | `A5J93JVGZG` (Afolarin Oyeleke personal team) |
| `PES_IOS_BUNDLE_ID` | `com.afolarin.pes6play` |
| `CODE_SIGN_IDENTITY` | `Apple Development` |

## Build (device, Release)

```bash
cd ~/Documents/fun_projects/PES-6-IOS-PORT
bash scripts/fetch-play.sh          # once / when pin changes
bash scripts/build-play-ios.sh
# compile-only (no Apple ID / provisioning):
# PES_IOS_SIGN=0 bash scripts/build-play-ios.sh
```

What the script does:

1. Applies the PES overlay (pad inject + iOS touch layer)
2. Bumps iOS deployment target to **15.0** (Xcode 27 rejects upstream’s 12.2)
3. Configures an Xcode project under `vendor/Play-/build_cmake/build/ios-xcode`
4. Tries Automatic signing with your Development Team + `get-task-allow`; if Xcode has no Apple ID session, falls back to an **unsigned** `Play.app` you finish in the IDE
5. Uses OpenGL ES by default (Vulkan optional if `VULKAN_SDK` is set)

**One-time Xcode account:** open Xcode → Settings → Accounts → add your Apple ID (the one behind team `A5J93JVGZG`). Without that, CLI signing cannot create a provisioning profile.

Output app (path may vary slightly):

```text
vendor/Play-/build_cmake/build/ios-xcode/Source/ui_ios/Release-iphoneos/Play.app
```

## Install on iPhone

### Path A — Xcode Run (best JIT)

1. `open vendor/Play-/build_cmake/build/ios-xcode/Play.xcodeproj`
2. Select the **Play** scheme, your **physical iPhone**, signing team = your Apple ID
3. **Product → Run** (keeps the process debugged → JIT works)
4. Optional: after attach, **Debug → Detach** so you can unplug; JIT usually stays until the app exits

### Path B — `devicectl` / drag-install

```bash
bash scripts/install-play-ios.sh
# or: IOS_DEVICE_ID=<udid> bash scripts/install-play-ios.sh
```

Or Xcode → **Window → Devices and Simulators** → drag `Play.app` onto the phone.

Then on the phone: **Settings → General → VPN & Device Management** → trust the developer cert.

Free personal-team builds expire ~7 days; rebuild/reinstall when they stop launching.

### Path C — SideStore / AltStore IPA

1. After a successful device build, package an IPA (from the Play! tree):

```bash
BUILD=vendor/Play-/build_cmake/build/ios-xcode
APP="$(find "$BUILD" -path '*/Release-iphoneos/Play.app' -print -quit)"
mkdir -p /tmp/pes-play-payload/Payload
rsync -a "$APP/" /tmp/pes-play-payload/Payload/Play.app/
( cd /tmp/pes-play-payload && zip -r "$PWD/../Play-PES.ipa" Payload )
```

2. Install **SideStore** (or AltStore) on the phone with your Apple ID
3. Sideload `Play-PES.ipa`
4. For JIT without Xcode: enable **Settings → AltServer JIT** inside Play!, and keep **AltServer** running on the Mac on the same network (Bonjour). See [Play! iOS notes](https://github.com/jpd002/Play-#running-on-ios) and [JIT guides](https://spidy123222.github.io/iOS-Debugging-JIT-Guides/)

**Warning:** launching a game **without JIT** → crash. Prefer Path A until AltServer JIT shows enabled.

## Put PES 2009 on the phone (no repo copies)

Play! has **File Sharing** (`UIFileSharingEnabled`).

1. Connect the iPhone
2. Finder (or Files on another device) → your iPhone → **Files** → **On My iPhone** → **Play!**
3. Copy **your** ISO (e.g. rename clearly: `PES2009EU.iso`) into that folder  
   - Or use Finder’s classic app File Sharing list for **Play!**
4. Open Play! → refresh / full scan in Settings if the cover grid is empty → tap the game

Do **not** put BIOS files anywhere for Play! — it uses HLE BIOS only.

## Touch controls on device

With this overlay, Play! starts in **pointer/touch inject** mode:

- Left half: floating stick + auto-sprint (same Mac thresholds)
- Right half: Match Attack/Defend diamond; BaL profile via on-screen **Match/BaL**
- Top HUD: `pad-inject:pointer match/attack …`

Details: [`docs/pad-input-ios.md`](docs/pad-input-ios.md), [`docs/touch-pointer-design.md`](docs/touch-pointer-design.md).

## JIT checklist

| Method | Notes |
|--------|--------|
| Xcode Run / Attach | Most reliable on stock iOS |
| AltServer JIT (in-app) | Needs AltServer on LAN; enable in Play! Settings |
| Jailbreak / older iOS quirks | See upstream README; not required for this hobby path |

If you see **“JIT unavailable”** and continue anyway, expect a crash at game launch.
