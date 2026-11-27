# Slice 09 NPC dialogue

Historical rollout slice. For current panel behavior and the subsequent design, see the [responsive UI guide](../README.md).

Keep existing NPC conversations usable by touch on a short landscape surface.
[Shared requirements](../README.md)

## Ownership and interfaces

- Own `UINpcTalk.*` under `src/client/IO/UITypes/` and the focused dialogue
  tests.
- Use the shared usable bounds, touch capture, and native field roles. Exercise
  layouts independently with existing NPC fixtures. Use the existing
  world input transform for the live NPC entry point. Send required shared
  dialog or world input changes to the coordinator.

## Implementation

1. Reflow NPC text, choices, scroll region, and navigation using the original
   frame and buttons. Preserve the active dialogue step and scroll position on
   resize. Keep back, next, yes or no, and close reachable in their existing
   dialogue modes. Edit text and numbers through the shared field path.
2. Preserve modal input priority. Verify the touch that opens a dialog cannot
   also advance it or reach a world control behind it. Keep existing mouse
   wheel and keyboard navigation behavior available.

## Acceptance

- Run applicable `npc_chat`, `npc_buttons`, `npc_dialog`, and `quest_conversation`
  cases. Use fixture-backed checks for long dialogue, branching choices, resize
  during a conversation, cancelled input, and completed and rejected responses.
- Verify live touch targeting, one NPC conversation, and a text or numeric
  response where the test environment provides one.
