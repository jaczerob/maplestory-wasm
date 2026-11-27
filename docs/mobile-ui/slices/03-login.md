# Slice 03 Login and world selection

Make the original login, world and channel selection, wait dialog, and login
notices usable in a compact landscape viewport. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UILogin.*`, `UIWorldSelect.*`, `UILoginWait.*`, `UILoginNotice.*`, and the
  `login_layout` cases. These sources live under `src/client/IO/UITypes/`.
- Use the shared usable rectangle, tap dispatch, and native editor. Use a fixture
  viewport and existing input callbacks to verify layouts independently of 01
  and 02. The production packet handlers and admission flow remain the callers.

## Implementation

1. Compose the existing `Login.img` title, signboard, fields, buttons, and
   frame. Keep the artwork proportions and position the signboard and its controls
   together. Keep the active field and the Login button reachable when keyboard
   space is limited. Recalculate text field bounds alongside sprite placement.
2. Mark the username and password field roles for the shared editor. Preserve
   masking, validation, the Save ID behavior, Enter, and the existing Login
   action. Keep the wait dialog and error notice readable within usable bounds.
3. Reposition the world and channel groups, keeping their original assets and
   selection states. Channel button rows in the active artwork have 30 logical
   pixels between them. Give compact touch rows enough spacing to support distinct
   hit regions. Preserve the selected world and channel during layout updates.

## Acceptance

- Run CTest `login_layout` with assets and `ui_login_order` with the regular
  suite. Verify compact and wide bounds, hit regions, keyboard-driven relayout,
  and the active field. Check a tap at a channel boundary and release outside.
- Verify credentials, rejected-login retry, Save ID, world and channel changes,
  and arrival at character selection in a ChromeDriver session and on touch devices.
