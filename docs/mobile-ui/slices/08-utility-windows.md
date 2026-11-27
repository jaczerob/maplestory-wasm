# Slice 08 Quest and utility windows

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Make the existing quest log, world map, party, key configuration, and game
options panels usable in compact landscape. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UIQuestLog.*`, `UIWorldMap.*`, `UIParty.*`, `UIKeyConfig.*`,
  `UIGameOptions.*`, and their focused tests. These sources live under
  `src/client/IO/UITypes/`. Slice 05 owns the docked quest tracker, minimap,
  and quickslot editor. Consume the existing bindings and settings APIs.
- Test with fixture bounds, quest and map data, and staged settings. The
  current window and input interfaces support independent checks.

## Implementation

1. Reflow the existing panels within usable bounds. Keep tabs, quest detail,
   map navigation, party actions, and close or back controls reachable. Reuse
   current scroll and paging behavior for long lists and map content.
2. Keep key configuration and game options usable with touch. Operate the
   existing key configuration controls through their current callbacks. Keep
   Apply, OK, and Cancel reachable. Preserve staged and saved values when
   resizing and preserve current behavior when cancelling.
3. Keep drag capture, keyboard navigation, and window reopening behavior.
   Apply the shared text editor where a panel supports typing. Coordinate
   additional shared tooltip needs with its owner in slice 07.

## Acceptance

- Run `quest_ui`, `tooltip_layout`, `quickslot_binding`, and `ui_window` as
  relevant. Exercise long quests, edges of interactive map content, absent
  party entries, disabled actions, and cancellation of staged settings.
- In the running client, navigate each panel using touch and verify that the
  corresponding desktop interactions still work. Verify quest scroll and
  selection through resize, a map action, and settings apply and cancel.
