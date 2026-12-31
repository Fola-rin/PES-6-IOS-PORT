# PES-6-IOS-PORT

Private hobby project: run **PES 2009 (PS2, PAL)** on Mac first, then iPhone, with Dream League–style touch controls (not a stock DualShock overlay). Includes a **Become a Legend** control profile.

## Emulator base

[Play!](https://github.com/jpd002/Play-) is fetched into `vendor/Play-` at a pinned commit (`scripts/fetch-play.sh` + `scripts/play-pin.txt`). Play! uses a built-in HLE BIOS — no external PS2 BIOS file is required or used.

ARMSX2 is **not** in scope unless a BIOS becomes available later.

## Layout

| Path | Purpose |
|------|---------|
| `vendor/Play-` | Upstream Play! checkout (local only; fetch via script) |
| `play-overlay/` | PES pad-injection sources applied onto Play! at build time |
| `configs/` | Touch-control profile stubs (`pes-2009`, `pes-2009-bal`) |
| `docs/` | Pad-input + pointer/touch design notes (Mac + iOS) |
| `scripts/build-play-macos.sh` | macOS Release build helper (applies overlay) |
| `scripts/build-play-ios.sh` | iOS device Release build + signing helpers |
| `scripts/install-play-ios.sh` | Install `Play.app` onto a connected iPhone |
| `local/` | **Your** ISO / saves only — never committed |
| `SETUP.md` | Mac + iOS build, sideload, JIT, local ISO placement |

## Hard rules

- No App Store / analytics / distribution tooling
- Never commit, fetch, or link BIOS, ISOs, or Konami/Sony assets
- Keep upstream license headers

## Quick start (Mac)

See [`SETUP.md`](SETUP.md).

```bash
git clone https://github.com/Fola-rin/PES-6-IOS-PORT.git
cd PES-6-IOS-PORT
bash scripts/fetch-play.sh
bash scripts/build-play-macos.sh
```

Place your own PES 2009 disc image under `local/iso/` (gitignored), then:

```bash
./vendor/Play-/build_cmake/build/macos-ninja/Source/ui_qt/Play.app/Contents/MacOS/Play \
  --disc "$PWD/local/iso/pes-2009.iso"
```

## Quick start (iOS)

```bash
bash scripts/fetch-play.sh
bash scripts/build-play-ios.sh
# Prefer: open the Xcode project and Run on device (JIT).
# Or: bash scripts/install-play-ios.sh
```

Copy your ISO into the Play! Files folder on the phone. Full signing / SideStore / JIT notes: [`SETUP.md`](SETUP.md).

## License

Play! and its dependencies retain their upstream licenses (see `vendor/Play-/License.txt`). Project overlay docs/configs in this repository are for private hobby use.
