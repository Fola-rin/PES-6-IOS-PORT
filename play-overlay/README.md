# Play! overlay (pad injection)

Sources and build hooks applied onto the pinned `vendor/Play-` checkout.

```bash
bash scripts/fetch-play.sh
bash scripts/apply-play-overlay.sh   # also run from build-play-macos.sh
bash scripts/build-play-macos.sh
```

| Path | Role |
|------|------|
| `files/Source/input/PesPadInjection.*` | Virtual DualShock 2 state; applied once per emulated frame |
| `files/Source/input/PH_GenericInput.cpp` | Upstream pad update + injection call |
| `files/Source/ui_qt/PesPadMacBridge.*` | Env/CLI, F-keys, floating stick + sprint → pad state |

`scripts/apply-play-overlay.sh` also patches `Source/CMakeLists.txt`, `ui_qt/CMakeLists.txt`, `mainwindow.cpp`, and `main.cpp`.

Pointer mode: left-half appear-at-contact stick, deadzone, R1 auto-sprint with hysteresis, optional double-tap sprint lock. See `docs/touch-pointer-design.md`.
