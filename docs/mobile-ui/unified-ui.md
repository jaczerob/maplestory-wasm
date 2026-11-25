# Unified game UI

One in-game UI for every screen size and input, styled after MapleStory M.
It replaces the Classic, Modern, compact-mouse, and touch HUDs and restyles
every in-game window. Login, world selection, character selection, character
creation, Cash Shop, and MTS keep their original screens. This plan replaces
the earlier touch HUD redesign and refines the [mobile UI rollout](README.md).

## Decisions

| Topic | Decision |
| --- | --- |
| Style | MapleStory M look: rounded translucent navy panels, gold and cyan accents, round action buttons. New artwork and code-drawn shapes are allowed. Item, skill, map, and character art still come from the asset bundle. |
| HUD options | Remove Classic and Modern, the Game Options HUD selector, and the `kitty.hudStyle` preference. |
| Layout | One layout for all surfaces, derived from the usable UI rectangle and UI scale. Input changes only the bottom action area. |
| Touch | Large on-screen controls: floating joystick, Attack, Jump, Pick Up, contextual Talk, potion, and a skill arc. |
| Desktop | Keyboard movement and a paged 12-cell action bar showing keybinds. No on-screen joystick. |
| Windows | One panel open at a time, same shell on every screen size. Flows that need two views (shop, storage, equipment) show both inside the panel. |

## Gameplay layout

```text
 Portrait Lv  HP ▓▓▓▓▓▓░░                   Minimap (collapsible)
              MP ▓▓▓▓▓▓▓▓                   (●)(●)(●)(●)  icon buttons
 Buffs
 Quest tracker (collapsible)

                              Playfield

 Chat preview                                Touch: skill arc around Attack
 Touch: joystick                             Desktop: paged 12-cell action bar
 ──────────────────────────── EXP ──────────────────────────────────────
```

- **Top-left:** portrait, name, level, HP and MP bars, buff icons beneath.
- **Top-right:** collapsible minimap with area name and a row of round icon
  buttons: Menu, Inventory, Quests, Cash Shop. Menu opens a grid of every
  panel and system action, replacing the Shop/Trade/Menu/System buttons.
- **Left edge:** collapsible tracker showing tracked quest progress.
- **Bottom edge:** thin full-width EXP bar with the percentage.
- **Chat:** one-line preview of the latest message. Tapping or pressing Enter
  opens a tray with history, target selector, and composer.
- **Touch action area:** Attack (about 72 CSS px) in the corner, with Jump,
  Pick Up, contextual Talk, a fixed potion slot, and four to six quickslot
  buttons in an arc. A page button cycles quickslot pages. Minimum target
  44 × 44 CSS px. Cooldown sweeps and item counts are drawn on each button.
- **Desktop action bar:** one row of 12 cells at the bottom center showing
  the key label, icon, cooldown sweep, and item count. Page arrows cycle
  through the saved quickslots (8–24). Hover tooltips and drag-to-bind remain.

Target the 568 × 320 usable CSS px landscape surface first, then 1280 × 720
and wider desktops. Under height pressure, collapse the tracker and minimap to
their launchers before shrinking any control.

## Panel shell

Every in-game window uses one shell: title bar, side or top tabs, close
button, and a content area sized to the usable rectangle. Opening a panel
closes the current one. Panels claim input inside their bounds and keep
gameplay input blocked while open.

| Panel | Contents |
| --- | --- |
| Character | Equipment with character preview, stats tab |
| Inventory | Item tabs, mesos, item actions |
| Skills | Skill book tabs, drag or assign to quickslots |
| Quests | Quest log and details |
| World map | `UIWorldMap` content |
| Party | `UIParty` content |
| Settings | Game options, key config, quickslot config |
| NPC shop / storage | Merchant or storage list beside the player inventory |
| NPC dialogue | Bottom dialog with NPC portrait and choice buttons |

Notices and confirmation dialogs (`UINotice`) use the same style as small
modals. The window classes keep their data, packets, and callbacks. Only
layout and drawing move into the shell. Panels keep the `UIWindow` base for
input routing and pointer capture; the shell fixes their position instead of
dragging. Update [ui-windows.md](../ui-windows.md) with the shell contract.

## Implementation notes

- **Code to replace:** `UIHudLayout`, `TouchHudLayout`, `HudStyle.h`, and the
  `layout_touch`, `layout_compact`, and `layout_modern` branches in
  `UIStatusbar` become one `UnifiedHudLayout`. Remove the
  `Constants::touch_first()` style branches outside input handling.
- **Reuse:** `Keyboard::get_quickslots()` and `get_maple_mapping()`,
  `UI::send_action`, `UITouchControls::handle_pointer` and `release_all`,
  `CharStats`, `Gauge`, `Icon`, the tooltips, `Textfield`, and the browser
  editor bridge. Movement from the joystick resolves to the existing arrow
  `KeyAction`s.
- **Rendering:** `GraphicsGL` draws bitmaps and solid rectangles only.
  Rounded panels, circles, and cooldown sweeps need either new image
  artwork or a raw-RGBA texture path for code-drawn shapes. Add one small
  style module that owns colors, radii, and generated textures, and use it
  from every panel.
- **Preserve:** v83 packets, saved key and quickslot bindings, server
  validation, pointer capture rules, drafts and scroll positions through
  resize, and the browser editor contract for text input.
- **Existing defect:** each map entry logs `MINIMAP button ... exceed window
  bounds (0,0 .. 0,0)`. Fix it while replacing the minimap.

## Work order

Each slice lands and is checked in Chrome before the next starts.

| Slice | Scope | Acceptance |
| --- | --- | --- |
| 1 Foundation | `UnifiedHudLayout`, style module and generated textures, removal of HUD options | Layout rects fit and do not overlap at 568 × 320 with insets, 1280 × 720, and 2560 × 1440. HUD selector and preference are gone. |
| 2 Top HUD | Status, buffs, minimap, icon buttons, quest tracker, EXP | Values update live. Collapse and expand work. Long names fit. No layout warnings. |
| 3 Touch controls | Joystick, Attack, Jump, Pick Up, Talk, potion, skill arc, cooldowns | Move and act at the same time. Cancelled or stale touches trigger nothing. One item use per tap. |
| 4 Desktop action bar | Paged 12 cells, key labels, cooldowns, counts, drag-to-bind | Hotkeys and clicks activate the right binding. Paging covers 8–24 slots. Rebinding updates the bar. |
| 5 Chat | Preview line, tray, composer | Send, switch target, keep drafts through resize, software keyboard on touch. |
| 6 Panel shell | Shell, Menu grid, then Character, Inventory, Skills, Quests, World map, Party, Settings | Every action each window exposes works by mouse, keyboard, and touch. |
| 7 Paired panels and dialogs | Shop, storage, NPC dialogue, notices | Buy, sell, store, retrieve, and complete conversations by mouse and touch. |

## Verification

- Focused native tests per slice: positive and rejected input, cancellation,
  boundary sizes, and layout rect checks. Update tests that assert the
  removed HUD modes (`edge_hud_test`, `hud_menu_test`, `quickslot_hud_test`,
  `touch_controls_test`, `viewport_test`, and related cases).
- Run the WASM build with `./scripts/build_wasm.sh --jobs 4`, deploy locally,
  and inspect in Chrome at 568 × 320 touch-first, 568 × 320 mouse,
  1280 × 720, and a wide desktop. Confirm on a real phone before sign-off.
- Update [docs/frontend.md](../../../docs/frontend.md) (HUD selector and
  layout description) and the quickslot notes in
  [ms-network-protocol.md](../ms-network-protocol.md) when the slices land.
