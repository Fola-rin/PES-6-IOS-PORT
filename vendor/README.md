# Emulator vendor directory

Play! is **not** stored in this git repository (avoids a nested clone / submodule push hassle).

Fetch the pinned revision:

```bash
bash scripts/fetch-play.sh
```

Pin: see `scripts/play-pin.txt`. Upstream: https://github.com/jpd002/Play-

PES pad-injection sources live in `play-overlay/` and are applied onto this checkout by `scripts/apply-play-overlay.sh` (also from `scripts/build-play-macos.sh`).
