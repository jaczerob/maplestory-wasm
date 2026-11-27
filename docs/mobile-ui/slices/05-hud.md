# Slice 05 HUD and chat

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Keep player status, quickslots, menus, minimap, quest tracker, buffs, and chat
usable on compact landscape. Use the original MapleStory HUD artwork and retain
the desktop HUD choices. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UIStatusBar.*`, `UIChatBar.*`, `UIHudMenus.*`, `UIQuickSlot.*`, `UIMiniMap.*`,
  `UIQuestTracker.*`, `UIBuffList.*`, `UIStatusMessenger.*`, and their focused tests.
  These sources live under `src/client/IO/UITypes/`.
- Consume the same central HUD region used by the touch-control placement
  contract. Test with fixture side reservations. Route quickslots through the
  existing mappings and text entry through the shared editor. Send any state
  registration changes to the coordinator.

## Implementation

1. Reflow the status and action groups within the safe HUD region. Keep HP, MP,
   EXP, level, chat, and menu access readable. Preserve the Modern and Classic
   settings and use their authored layouts where they fit. Keep minimap, tracker,
   buffs, and messages inside usable bounds when expanded or reopened.
2. Make existing quickslot buttons reachable by touch. When the whole row cannot
   fit, use the existing expand or navigation controls to reach all slots. Preserve
   order, bindings, item counts, cooldowns, and keyboard access. In the quickslot
   editor, keep selection and confirmation usable by touch.
3. Reflow the chat entry and transcript. Preserve drafts, scroll position, input
   channel, and open or collapsed state through resize. Keep send and dismiss
   reachable while the system keyboard is open. Reserve the active editor area
   during the edit without reinitializing chat or quickslots.

## Acceptance

- Run asset CTest `edge_hud`, `hud_menu`, `quickslot_hud`, and `quickslot_ui` as
  applicable. Verify both HUD styles, long text, populated and empty quickslots,
  menu activation, and chat draft retention through resize and keyboard changes.
- Check compact and wide layouts in a ChromeDriver session and on a touch device. Verify
  chat send, quickslot activation, and access to expanded map and menu controls.
