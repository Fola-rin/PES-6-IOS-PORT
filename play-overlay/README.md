# Play! overlay (pad injection)

Sources and build hooks applied onto the pinned `vendor/Play-` checkout.

```bash
bash scripts/fetch-play.sh
bash scripts/apply-play-overlay.sh   # also run from build-play-macos.sh / build-play-ios.sh
bash scripts/build-play-macos.sh
bash scripts/build-play-ios.sh
```

| Path | Role |
|------|------|
| `files/Source/input/PesPadInjection.*` | Virtual DualShock 2 state; applied once per emulated frame |
| `files/Source/input/PesPadTouchModel.*` | Shared stick / sprint / contextual actions (Mac + iOS) |
| `files/Source/input/PH_GenericInput.cpp` | Qt pad update + injection call |
| `files/Source/PH_Generic.cpp` | iOS pad update + injection call |
| `files/Source/ui_qt/PesPadMacBridge.*` | Mac env/CLI + pointer → touch model / pad state |
| `files/Source/ui_ios/PesPadIOSBridge.*` | iOS multi-touch overlay → touch model / pad state |
| `files/Source/ui_ios/PesPad.entitlements` | `get-task-allow` for device JIT via Xcode |

`scripts/apply-play-overlay.sh` also patches CMake lists, Qt mainwindow/main, and iOS `EmulatorViewController` / `AppDelegate`.

Pointer/touch mode: floating stick + sprint, right-half contextual Attack/Defend zones, Shoot hold/flick, Match/BaL profiles. See `docs/touch-pointer-design.md` and `docs/pad-input-ios.md`.
