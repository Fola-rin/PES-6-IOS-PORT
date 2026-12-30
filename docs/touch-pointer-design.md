# Mouse / trackpad → touch layer (Mac design note)

Phase 2+ will share one touch-input model between Mac pointer testing and iOS touches. No implementation in Phase 1 beyond this note.

## Goal

Prove floating stick, auto-sprint hysteresis, contextual buttons, and shoot flicks on Mac **before** any iOS UI work.

## Mapping idea

| Pointer event | Touch-layer meaning |
|---------------|---------------------|
| Left-half press + drag | Floating left stick appear-at-contact; deflection from drag distance |
| Left-half release | Stick recenter / cancel |
| Right-half tap / hold / flick | Contextual face actions (Pass / Through / Shoot / Cross, or defend set) |
| Hold on Shoot + release / flick | Charge `SQUARE`; flick up → chip combo; flick sideways → finesse combo (from config) |
| Optional modifier keys | Debug: lock sprint, toggle HUD, menu mode |

Play!’s existing `CInputProviderQtMouse` only exposes **mouse buttons** as binding targets — not cursor position as an analog stick. The future touch layer should **not** overload that provider for stick simulation; instead:

1. Own a small Mac overlay or window event filter (Qt or AppKit) that converts pointer → virtual DualShock state.
2. Publish that state through the Phase 2 injection path (`docs/pad-input-macos.md`) once per emulated frame.
3. Keep the same state struct the iOS UIKit/SwiftUI layer will fill later.

## Latency

Push pad state once per emulated frame into `CPH_GenericInput` / binding path — no extra queued frame of lag.

## Out of scope for this note

- Implementing the overlay
- Changing Play! HID code
- iOS hit-testing
