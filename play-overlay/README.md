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
| `files/Source/ui_qt/PesPadMacBridge.*` | Env/CLI, stick, sprint, contextual actions, BaL profile → pad state |

`scripts/apply-play-overlay.sh` also patches `Source/CMakeLists.txt`, `ui_qt/CMakeLists.txt`, `mainwindow.cpp` / `.h`, and `main.cpp`.

Pointer mode: floating stick + sprint, right-half contextual Attack/Defend zones, Shoot hold/flick, Match/BaL profiles. See `docs/touch-pointer-design.md`.
