# Responsive game UI

The C++ client uses one in-game HUD. Screen space determines layout and primary input determines the action controls. Desktop uses keyboard bindings and a paged action bar. Touch-first play uses landscape controls for movement, attack, jump, pickup and NPC interaction. Entry screens and Cash Shop retain their original artwork.

## Working on the current client

- [Windows and panel shell](../ui-windows.md) documents the implemented `UIWindow` and `UIPanel` interfaces, positioning, modal behavior and input routing. `UnifiedHudLayout` computes the usable HUD and panel rectangles.
- [Layout diagnostics](../ui-layout-diagnostics.md) and [client tests](../testing.md) cover geometry, hitboxes and runtime inspection. Keep drawing and pointer transforms consistent across CSS pixels, framebuffer pixels and UI units.
- The [unified visual redesign](unified-ui.md) describes the next revision. The current `UIPanel` shell centers panels with a 640 CSS-pixel width cap. The design calls for full-width windows. Check source and the running client when deciding what to change.

## Validate an interaction

Use ChromeDriver to start a fresh session. Check compact landscape (568 × 320 CSS pixels), desktop and wide layouts. Exercise the affected pointer, keyboard, focus and cancellation paths. Inspect the rendered result before and after resize. Quit the driver when finished.

For changes involving phone keyboards or orientation, verify the affected flow on a real device as well. Use ChromeDriver for Android Chrome where available. Record the device and any coverage still pending. Check that rotating preserves session state and clears held touch actions. Desktop emulation alone cannot establish physical keyboard or touch behavior.

## Original rollout records

| Slice | Can start after | Acceptance |
| --- | --- | --- |
| [01 Viewport and orientation](slices/01-viewport.md) | Shared interfaces | Surface fits and rotates without changing session state. |
| [02 Touch and text input](slices/02-input.md) | Shared interfaces | Tap, drag, and edit use existing components and clear capture reliably. |
| [03 Login and world selection](slices/03-login.md) | Shared interfaces | Original screens accept credentials and reach character selection by touch. |
| [04 Character selection and creation](slices/04-characters.md) | Shared interfaces | Touch users can select or create a character and reach a map. |
| [05 HUD and chat](slices/05-hud.md) | Shared interfaces | HUD, menus, map aids, quickslots, and chat remain usable at compact sizes. |
| [06 Touch gameplay controls](slices/06-gameplay-controls.md) | Shared interfaces | Players can hold movement and perform another action. Desktop shows the existing HUD. |
| [07 Character and inventory windows](slices/07-windows.md) | Shared interfaces | Inventory, equipment, stats, and skills work by touch. |
| [08 Quest and utility windows](slices/08-utility-windows.md) | Shared interfaces | Quests, maps, party, and settings work by touch. |
| [09 NPC dialogue](slices/09-npc-dialogue.md) | Shared interfaces | Players can open and complete NPC conversations by touch. |
| [10 NPC shops and storage](slices/10-shop-storage.md) | Shared interfaces | Shop and storage actions remain reachable and preserve transaction behavior. |
| [11 Cash Shop and MTS](slices/11-cash-shop.md) | Shared interfaces | Original shop artwork and actionable content fit a compact surface. |


Slices 05–10 preserve the original touch HUD and window proposals. Use the unified design for subsequent visual changes and the component guide above for current behavior. The [viewport contract](../responsive-viewport/contract.md) and its [coordination record](../responsive-viewport/progress.md) document the earlier rendering work.
