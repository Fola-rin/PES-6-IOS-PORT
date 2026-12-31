# Pad input — iOS

Same virtual DualShock 2 path as Mac (`CPesPadInjection`), driven by shared `PesPadTouchModel` and `PesPadIOSBridge`.

## Enable

iOS builds default to **pointer/touch inject on** (Dream League–style overlay). Stock DualShock virtual pad is hidden while inject is active.

| Control | Gesture |
|---------|---------|
| Move / sprint | Left-half floating stick; drag past ~0.75 → auto R1; double-tap → sprint lock |
| Attack / Defend actions | Right-half diamond (same layout as Mac) |
| Pause / Menu | Top-right zones |
| Match ↔ BaL | Bottom-left **Match/BaL** button (or `A/D` corner for Attack↔Defend) |

Bindings mirror [`touch-pointer-design.md`](touch-pointer-design.md).

## HUD

Top strip:

```text
pad-inject:pointer match/attack stick:0.82 R1:1 sprint:auto act:Pass
```

## Build / install

See [`SETUP.md`](../SETUP.md) iOS section (`scripts/build-play-ios.sh`, signing, JIT, ISO via Files).
