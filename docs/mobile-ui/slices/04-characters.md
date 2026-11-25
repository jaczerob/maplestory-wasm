# Slice 04 Character selection and creation

Make the existing roster and character creation screens usable in compact
landscape, including empty accounts and the secondary password keypad when
applicable. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UICharSelect.*`, `UICharCreation.*`, `UISoftKey.*`, and `character_layout`
  tests. These sources live under `src/client/IO/UITypes/`.
- Consume the shared viewport and field roles. Use existing roster and
  appearance fixtures. Layout, selection, and creation can be checked independently
  of the login and gameplay slices with a fixture viewport and input events.

## Implementation

1. Keep the original character sprites, tiles, names, details, navigation, and
   action buttons. Reposition the roster and detail groups on compact surfaces.
   Compute avatar, text, slot, and hit positions from the same anchors. A single
   tap selects a slot. The original Select button enters the map.
2. Fit the original avatar preview, appearance controls, name board, and confirms
   in creation. Register the name field with the shared editor. Keep current
   appearance and name data during resize, invalid-name feedback, and a trip back
   to the existing roster. Cancel creation without altering roster data.
3. Fit the original `Login.img/Common/SoftKey` keypad and its controls when
   a PIC is required. Preserve the current selection, registration, and deletion
   behavior and server validation. Verify that any new diagnostic paths omit PIC
   and other credentials.

## Acceptance

- Run asset CTest `character_layout`. Exercise empty and populated pages,
  reactivation after creation cancel, paging with a selected character, layout
  change during edit, disabled slots, and invalid names. Check touch targets for
  Select, New, and Delete without invoking an unrequested action.
- In the running client, enter the game from an existing character and a newly
  created one. Verify the keypad if enabled in the authorized test environment.
