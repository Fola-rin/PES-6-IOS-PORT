# Mouse / trackpad → touch layer (Mac)

Shared touch-input model between Mac pointer testing and future iOS touches.

## Goal

Prove floating stick, auto-sprint hysteresis, contextual buttons, and shoot flicks on Mac **before** iOS UI work. This doc is the mapping plan; the **injection proof** (virtual DualShock 2 into Play!) is implemented — see [`pad-input-macos.md`](pad-input-macos.md).

## Current Mac proof (pointer mode)

Enabled with `PES_PAD_INJECT=pointer`, `--pes-pad-inject pointer`, or F9:

| Pointer event | Virtual pad |
|---------------|-------------|
| Left-half press + drag | Left stick (deflection from drag, ~72px radius) |
| Left-half release | Stick recenter |
| Right-half left-click | CROSS while held |
| Right-click | CIRCLE |
| Middle-click | SQUARE |

State is published through `CPesPadInjection` once per emulated frame (`CPH_GenericInput::Update`). No floating stick chrome yet — pointer only drives the pad model.

## Future mapping (DLS-style layer)

| Pointer event | Touch-layer meaning |
|---------------|---------------------|
| Left-half press + drag | Floating left stick appear-at-contact |
| Left-half release | Stick recenter / cancel |
| Right-half tap / hold / flick | Contextual face actions (Pass / Through / Shoot / Cross, or defend set) |
| Hold on Shoot + release / flick | Charge `SQUARE`; flick up → chip; flick sideways → finesse (from config) |
| Optional modifier keys | Debug: lock sprint, toggle HUD, menu mode |

Play!’s `CInputProviderQtMouse` only exposes **mouse buttons** as binding targets — not cursor position as an analog stick. The touch layer must **not** overload that provider for stick simulation; keep using `CPesPadInjection` / `PesPadMacBridge`.

## Latency

Push pad state once per emulated frame into `CPH_GenericInput` — no extra queued frame of lag.

## Out of scope here

- Floating stick / button chrome UI
- Changing Play! HID code
- iOS hit-testing
