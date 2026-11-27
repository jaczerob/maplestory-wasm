# Slice 10 NPC shops and storage

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Make existing NPC shops and storage usable by touch on a compact landscape
surface. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UIShop.*`, `UIStorage.*`, and focused shop and storage tests. These
  sources live under `src/client/IO/UITypes/`.
- Use shared bounds, modal capture, and native field roles. Exercise shops and
  storage directly with item data and packet fixtures, independent of the
  preceding NPC conversation and the gameplay overlay. Coordinate changes to
  shared quantity dialogs with the coordinator.

## Implementation

1. Reflow original shop and storage groups around selected item details, list
   navigation, and existing confirm or cancel controls. Preserve scroll,
   item selection, and the active tab through resize.
2. Keep the original transaction dialogs reachable and use the shared editor
   for quantities. Preserve limits, unavailable actions, and request and
   response handling. Prevent duplicate activation from a tap or dialog
   transition.

## Acceptance

- Use behavior fixtures to check selection, list scrolling, quantities at and
  beyond limits, transaction cancellation, single submission, and capacity or
  unavailable-item rejection.
- In the running client, open an NPC shop and storage, navigate and select an
  item by touch, and cancel a confirmation. Exercise commit paths through
  fixtures or an authorized disposable test account. Verify desktop wheel and
  keyboard interaction in the same panels.
