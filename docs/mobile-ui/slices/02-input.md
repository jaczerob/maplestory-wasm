# Slice 02 Shared touch and text input

Implement the touch and browser text behavior in UI-5, UI-6, and UI-9. This slice
provides the same input path to login, character creation, chat, and in-game
editors. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `IO/InputQueue.h`, `IO/UIElement.*`, `IO/UIWindow.*`, `IO/Components/Textfield.*`,
  the base button components as needed, and focused input tests. Own any separate
  browser input script. Send `web/index.html`, `Window.*`, and `UI.*` wiring to
  the coordinator.
- Consume the agreed surface snapshot and publish touch and text-edit events at
  the existing queue boundary. Use fixture windows and text fields for independent
  testing. Each feature slice supplies its field roles and layout.

## Implementation

1. Apply `PointerEvent` down, move, up, and cancellation to the shared input path.
   Preserve the existing GLFW mouse path. A completed touch tap activates the
   intended control once. Drag, capture loss, and a stale release clean up their
   interaction without activating another control. Suppress duplicate compatibility
   events within the touch surface. Route a drag in scrollable content through
   its existing scroll or slider path and keep native editing gestures available.
2. Anchor the transparent browser editor to the current field. Focus it directly
   from the tap, then queue edits so game code applies them at a safe point.
   Keep the native input focusable and let C++ draw the field, caret, and masking.
   Treat focus moving from the canvas into this editor as staying in the game.
   Use the existing desktop key behavior when the native editor is inactive.
3. Handle typing, paste, selection replacement, deletion, and composition as text
   edits. Preserve the field's accepted characters and length rules. Validate the
   field identity before applying edits or submission. Blur and clear the native
   value on retirement, with draft ownership remaining in C++ until its existing
   screen clears it. Prevent active editor keys from triggering gameplay.

## Acceptance

- Extend `textfield`, `input_queue`, and `ui_window` behavior tests as relevant.
  Cover one activation, dragging out, pointer cancellation, capture cleanup,
  scrolling without activation, paste and deletion, limit handling, and late
  edits to a replaced field.
- Verify tap-to-keyboard, paste, selection replacement, and Enter on iPhone
  Safari and ChromeDriver-managed Android Chrome. In a desktop ChromeDriver session, verify pointer capture, wheel
  scrolling, keyboard navigation, and shortcuts.
