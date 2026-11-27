# Slice 07 Character and inventory windows

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Adapt the existing inventory, equipment, stats, and skill panels for compact
landscape and touch. [Shared requirements](../README.md)

## Ownership and interfaces

- Own `UIItemInventory.*`, `UIEquipInventory.*`, `UIStatsInfo.*`, `UISkillBook.*`,
  shared tooltip layout in `IO/Components/`, and their focused tests.
- Use fixture usable bounds, pointer input, and existing test data to exercise
  these windows without the HUD, NPCs, or touch gameplay overlay.

## Implementation

1. Review each window's active controls, nested dialogs, and existing open route.
   Keep the original frame and actionable content accessible inside the usable
   rectangle. Reflow where space permits and use existing scrolling or paging
   for dense panels. Clamp on resize and reopen while preserving user drag
   positions when they remain reachable. [Window conventions](../../ui-windows.md)
2. Give existing hover or right-click actions a touch path where needed. Use
   item or skill selection and existing action buttons where available. Keep
   tooltips reachable when there is no hover, and keep a single tap or scroll
   from accidentally executing an item or destructive action.
3. Preserve item drag capture, scrolling, selected slots, requirements, and
   disabled states. Route equip, item use, skill, and confirmation actions
   through the current handlers and validation.

## Acceptance

- Run `ui_window` and applicable asset cases for inventory, equipment, stats,
  and tooltips. Check moved and reopened panels, long entries,
  cancelling a drag, release outside, disabled controls, and confirmation paths.
- In the running client, check the existing panel entry points on desktop and
  touch. Verify readable details, item selection and equip behavior, and a
  skill interaction.
