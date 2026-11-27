# Slice 06 Touch gameplay controls

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Make core gameplay actions reachable by touch in landscape. The overlay is
visible during touch-first gameplay and uses existing MapleStory artwork.
[Shared requirements](../README.md)

## Ownership and interfaces

- Own the touch gameplay overlay component under `src/client/IO/UITypes/` and
  its focused tests. Search the existing UI components and input callers before
  adding the overlay. Send state registration, game action routing, and build
  wiring to the coordinator.
- Consume the side regions and typed action route from the shared interfaces.
  Use fixture regions and an action recorder. Use `KeyAction` and existing
  input mappings for directions, jump, attack, and pickup. Quickslots remain
  owned by slice 05. NPC interaction can use existing world targeting.

## Implementation

1. Check `UIWindow.img/KeyConfig` action icons and current MapleStory arrow
   artwork. Reuse existing control rendering and original sprites with suitable
   origins and states. Surface any missing artwork to the coordinator according
   to the frontend instructions.
2. Put directional controls in the left region and jump, attack, and pickup in
   the right region. Support independent pointer IDs so movement can continue
   during a second action. Use native press and release game semantics and the
   same directional context handling for climbs and portals. Route actions
   through existing modal and gameplay gates.
3. Release actions on up, cancel, lost capture, app blur, rotation, and game
   state transitions. Clear a held touch action even if its release arrives after
   a layout or state change. Track which input owns each hold so releasing a
   touch preserves a simultaneous keyboard hold. Give open panels and text
   editors priority over the gameplay regions.

## Acceptance

- Test held movement plus jump or attack, separate pointer release, an invalid
  second pointer, cancellation, modal entry, and touch and keyboard overlap.
  Confirm that blocked actions and the mouse-first profile leave no active touch
  holds. Verify exactly one route for each configured action.
- On a real touch device, move and jump together, climb, use a portal, attack,
  loot, and move again after focus loss. Confirm desktop shortcuts and mouse input
  still work with the overlay hidden.
