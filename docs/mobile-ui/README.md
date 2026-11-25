# Responsive MapleStory UI requirements and implementation plan

Kitty uses one C++ UI for touch and desktop. The original MapleStory login,
world and channel selection, character selection, and character creation remain
the entry flow. The same components adapt to the available space and keep their
original MapleStory artwork. Phones play in landscape. Touch-first gameplay
gets on-screen controls. Desktop gameplay uses its existing keyboard and mouse.
The in-game HUD and windows follow the [unified game UI](unified-ui.md), which
supersedes the HUD, control, and window guidance in slices 05–10 below.

## Technical requirements

| ID | Requirement |
| --- | --- |
| UI-1 | Reuse the existing MapleStory entry screens, component classes, artwork, animations, and selection states. In-game HUD and windows use the MapleStory M style in the [unified game UI](unified-ui.md). Reposition original groups on compact surfaces. Keep authored arrangements where they fit. Read WZ/NX inputs and active assets in place. |
| UI-2 | Fit the browser canvas inside the available surface. Retire the browser's 1280 × 720 floor for this rollout. Keep CSS bounds, framebuffer pixels, UI logical units, and world units distinct. Share transforms between drawing and pointer input. Keep world zoom independent of UI size and retain the existing framebuffer pixel budget. |
| UI-3 | Use screen space to choose layout and primary input capability to choose touch controls. A narrow desktop uses the compact composition with desktop input. Start with a coarse primary pointer, no primary hover, and reported touch support for touch-first classification. Validate on a touchscreen laptop as well as phones. [W3C input media features](https://www.w3.org/TR/mediaqueries-4/#mf-interaction) |
| UI-4 | In portrait on touch-first devices, show a rotate notice using existing MapleStory notice art. Keep the session, current screen, selections, and in-progress text when rotating. Suspend game input and release held touch actions while the notice is active. Detect orientation independently of the keyboard-reduced visible viewport. |
| UI-5 | Reuse the C++ `Textfield` for visible text, masking, and submission. A transparent, focusable browser editor opens the system keyboard from the tap and queues edits through the existing input boundary. Keep the focused field and a submit action reachable with the keyboard open. Preserve per-field limits, validation, and desktop key handling. [WebKit focus behavior](https://bugs.webkit.org/show_bug.cgi?id=195884) · [Chrome viewport behavior](https://developer.chrome.com/blog/viewport-resize-behavior) |
| UI-6 | Give frequently tapped controls roughly 44 × 44 CSS pixels of hit area where practical. Reflow tightly packed controls to avoid intersecting hit regions. Use one activation per tap and clear capture when a gesture is cancelled. Preserve mouse hover, wheel, drag, and keyboard shortcuts. [W3C pointer events](https://www.w3.org/TR/pointerevents/latest/) |
| UI-7 | Touch players can move, climb or use directional portals, jump, attack, loot, use configured quickslots, talk to NPCs, and chat. Movement and a second action must work together. Use the current game action route and respect modal, transition, and gameplay gates. Release held actions on cancellation, focus loss, rotation, or a blocked game state. |
| UI-8 | Keep primary actions, status, chat, and relevant dialog controls reachable. Use existing pagination, sliders, and window clamping for dense content. Retain selection, scroll, drafts, and user window positions through resize and panel reactivation. Use the single [unified game UI](unified-ui.md); Classic and Modern HUD options are removed. |
| UI-9 | Preserve v83 packets, session transitions, server validation, account settings, key bindings, and existing login error paths. Keep credentials in the edit and login flow. Clear browser field state when it is retired and keep credentials out of logs, captures, and test fixtures derived from real accounts. |

The compact target for early checks is a **568 × 320 CSS-pixel** usable
landscape viewport with the keyboard closed. Use measured space at runtime.
Test the shorter visual viewport produced by the real keyboard
separately. This plan applies the portrait notice to touch-first tablets as well
as phones. The initial dimensions and classification rule are implementation
defaults to verify in slice 01.

## Shared interfaces and ownership

The coordinator establishes the following contracts before parallel assignments.
Use the public signatures from the shared starting revision in each handoff.

| Contract | Inputs and outputs |
| --- | --- |
| Surface and layout | The browser supplies canvas bounds, usable visible bounds and safe insets in CSS pixels, density, effective orientation, and input profile. Extend the existing viewport model to expose a usable UI rectangle in logical coordinates. Existing logical width and height getters still describe the UI projection. Use stable surface dimensions for world sizing while a software keyboard is open. |
| Touch pointer | Queue pointer ID, phase, and position normalized from the canvas rectangle. A primary touch can drive the existing UI cursor and window capture. Gameplay controls can consume separate pointer IDs. Associate events with the active layout so a stale release can clear a hold without activating a control in the new layout. |
| Browser text editing | Publish the live field's CSS bounds, input type, limit, and a focus identity that expires when the field becomes inactive. The browser focuses an editable element within the tap callback. Queue value, selection, composition completion, and submit or blur intent. C++ applies edits to the current field and runs its existing callbacks. |
| Gameplay actions and HUD placement | Submit a typed action and a press or release with an input source through the existing game action route. The layout supplies a central HUD region and side regions for touch controls from the same usable rectangle. HUD and overlay slices can each use fixture rectangles during development. |

The coordinator owns [web/index.html](../../web/index.html), `Window.*`,
`UI.*`, `UIStateLogin.*`, `UIStateGame.*`, `src/client/CMakeLists.txt`, and
`tests/CMakeLists.txt`. Freeze where browser events are queued, where viewport
changes are applied, and which state owns the portrait notice and gameplay
overlay. Use the existing
`MapleWasmUI.flushResize` timing and `InputQueue` so browser callbacks avoid
entering suspended game code during Asyncify asset reads. Slice owners may
propose small integration hunks to the coordinator. Each feature slice owns
its component files and focused tests. Keep common production sources and test
doubles in sync when changing an interface.

Use the existing viewport, layout, and UI window contracts for rendering and
capture. This plan updates the earlier desktop viewport minimum and adds touch
input. [Viewport contract](../responsive-viewport/contract.md) · [Floating windows](../ui-windows.md) · [Layout diagnostics](../ui-layout-diagnostics.md)

## Work order and acceptance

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

Assign each slice separately against the same revision that contains the agreed
interfaces. Slice checks can use existing fixtures or boundary doubles while
other features are in progress. Landing a feature requires its shared runtime
hooks and the applicable end-to-end check. Assign separate checkouts when
parallel changes would otherwise share a working tree or build directory.

1. **Entry milestone.** Integrate 01–04. Sign in, reject an invalid login and
   retry, select a world and channel, and enter the game with an existing and a
   newly created character. Verify rotation with the software keyboard open.
2. **Playable milestone.** Add 05, 06, and 09. On a
   touch-first device, move and jump together, attack, loot, activate a quickslot,
   use a portal, advance NPC dialogue, and send chat. Verify input recovery after
   a cancelled touch, focus loss, and a map transition.
3. **UI coverage milestone.** Integrate 07, 08, 10, and 11.
   Exercise each reachable panel and each pointer or keyboard action it exposes.
   Run wide and compact desktop regression checks across all three milestones.

## Verification and handoff

- Use focused Node harnesses and CTest cases for positive, rejected, cancelled,
  and boundary behavior. Native tests and asset captures verify geometry and
  routing. Inspect appearance and interaction in the running WASM client.
  [Client testing guide](../testing.md)
- Verify on real iPhone Safari and Android Chrome in landscape with the browser
  bars visible and the keyboard open where relevant. Rotate to portrait and
  back once during entry and once in a map. Check narrow desktop Chrome below
  the old floor, the 1280 × 720 desktop reference, and a wider desktop. Repeat
  representative pointer checks at different device pixel ratios and with
  browser zoom or fullscreen. [Earlier viewport verification](../responsive-viewport/progress.md)
- Use the existing local stack and authorized test accounts for desktop game
  flows. Physical devices need a test endpoint they can reach for the page,
  game proxy, and asset service. The workspace Compose services bind to
  loopback by default. Retain the page's existing cross-origin isolation and
  the configured WebSocket transport on the test endpoint.
- Run focused builds sequentially with the repo job limit. The coordinator
  verifies the integrated build in Chrome and records real-device evidence
  before signing off each applicable milestone. Verify the compact HUD and
  desktop regression matrix before releasing the canvas-floor change.
- Each agent returns the exact changed files, shared integration hunks, observed
  behavior, checks and results, and any outstanding device or coverage limits.
  Capture layouts without visible credentials or account details.
