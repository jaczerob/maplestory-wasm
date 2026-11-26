# Floating windows

Every floating panel and dialog derives from `UIWindow`. Docked HUD elements
(chat, status bar, buff icons) and full-screen scenes derive from `UIElement`.

`UIWindow` owns title-bar dragging, pointer capture, screen-edge clamping, and
movement notifications. Its `send_cursor` and `remove_cursor` entry points are
final so individual controls cannot accidentally bypass an active window drag.
Implement `send_window_cursor` and `remove_window_cursor` for custom controls;
delegate unhandled input to the corresponding `UIWindow` hook.

The default drag area is the first 20 pixels across the current window width.
A window can supply another area through its constructor or `dragarea`, for
example Quest Helper's 25-pixel header. Header buttons retain priority. A custom
`is_in_range` must include `in_drag_area` while its panel is visible.

Use `set_default_position` for layout anchors that can be recalculated, such as
centering NPC dialogue after its content changes. Once a user moves the window,
subsequent layout updates preserve that position. Call `keep_on_screen` after
changing a panel's dimensions. Child elements with cached absolute coordinates
can update them in `position_changed`.

`UIDragElement<PositionSetting>` is the Settings adapter for persistent window
positions. It contains no input handling. Register each position setting in
`Configuration` so it participates in loading and saving; a negative default
coordinate indicates that the window should use its initial layout anchor.

## Panel shell

In-game panels use `UIPanel` (`IO/Components/PanelShell.h`), a `UIWindow` drawn
as the window frame from [the unified UI spec](mobile-ui/unified-ui.md#components):
a `HEADER` band with the title and a bare Close glyph, optional left navigation
or underline tabs, and a light `BODY`. Menu, Game Options, the Quick Slot editor,
Character, Inventory, Skills, Key Config, NPC Shop, Storage, Quests, World map,
and Party use it.

- **Sizing:** every panel fills `Constants::usable_ui()`. `PanelFrame::compute`
  owns the rects: header `clamp(11% of H, 40, 64)`, Close a header-height
  square, navigation `clamp(12% of W, 96, 156)` wide with rows
  `clamp(12.5% of H, 40, 90)`, and a 40 px tab strip (44 on touch). Metrics are
  CSS pixels converted with `Constants::ui_pixels`. Panels do not drag and
  ignore saved positions.
- **One panel:** constructing a panel or toggling one on closes the open panel
  through its `close()`. Activate panels with `emplace`, `toggle_active`, or the
  protected `open()` (used by packet-opened panels), not `makeactive`. Toggling a
  panel off does not call `close()`.
- **Input:** the shell handles the close button and tabs, then `UIWindow` input
  and the `buttons` map. Escape press calls `close()`. Panels claim pointer input
  inside their bounds. Gameplay keys keep their existing routing.
- **Close button:** the code-drawn `UIIcons::Glyph::CLOSE`; the shell reads no NX
  art itself, so any target linking `PanelShell.cpp` also links `UIIcons.cpp`.

To adopt the shell:

1. Derive from `UIPanel` and pass the title, tab labels, and `UNDERLINE` or
   `NAVIGATION` to its constructor. End the constructor with
   `update_screen(Constants::viewwidth(), Constants::viewheight())`.
2. Place controls in `layout_content()` inside `content()` (the body inset by
   12 px) or `body()` (edge to edge), both in screen coordinates; `panes({55, 45})`
   splits the body into columns and `header_actions()` is the header strip before
   Close. `buttons` keep window-relative positions; `place_button(id,
   screen_rect)` converts for you. `PanelButton` shapes: `BUTTON` (primary,
   secondary, or tertiary), `ROUND` glyph or icon circles with an optional label
   below, `TAB`, `NAV`, `TOGGLE` (on while selected), and bare `GLYPH`.
   `PanelButton::place_row` lines buttons up right to left at their
   `natural_width()` (or split evenly with `fill`); `set_enabled` shows an
   unavailable action without hiding it. `paired_content(min_width)` splits the
   content into two views side by side, stacked when narrower. Small controls
   (stepper, segmented control, section band, item slot, chips, key chips) are in
   `PanelControls.h`; list cards are `PanelList` rows; `DialogFrame` lays out
   modal cards. Labels go through `draw_text_in` (`TextFit.h`), which centres the
   font's glyph box in a rect.
3. Draw in `draw_content()`. `UIPanel::draw` is final and draws the chrome,
   the content, and then `buttons`.
4. Read NX art in `load_art()`, which runs once from the first `update()`.
   Never read NX data in the constructor, `update_screen`, or packet handlers.
5. Override `close()` to discard drafts, then call `UIPanel::close()`. Close
   paths (X, Escape, Cancel, another panel opening) all end there.
6. Delegate unhandled cursor input to `UIPanel::send_window_cursor` and
   `UIPanel::remove_window_cursor`. Override `tab_changed` for tabs; read the
   current tab with `selected_tab()` and switch with `select_tab()`. Read a
   tab's screen rectangle with `tab_bounds(i)`. `set_tab_visible(i, false)`
   removes a tab and reflows the strip; `set_tab_enabled(i, false)` keeps it
   drawn but ignores presses.

NPC Shop and Storage pair two `PanelList` views (`IO/Components/PanelList.h`):
scrollable item rows with icon, name, detail, and count. Shop puts the merchant's
stock with Buy beside the player's inventory with its own tabs, Sell, and
Recharge (stars and bullets on the Use tab). Storage uses the shell tabs for both
views, with Take, Sort, Take Mesos, Store, and Store Mesos. Packets only store
ids; names and icons load in the next `update()`. A tap selects a row; on desktop
a second click or a right click acts as before. Closing either panel sends its
leave packet.

NPC dialogue (`UINpcTalk`) and notices (`UINotice`) are `UIWindow`s drawn in the
same style, not shell panels. NPC dialogue sits across the bottom of
`UnifiedHudLayout::panel` (`NpcDialogLayout::compute`), at most 60% of its height,
with a circular NPC portrait and name plate, scrolling text, tappable `#L` rows,
and pill buttons. Packets store the page; the next `update()` loads the portrait,
expands macros, and lays it out. Enter confirms, Up and Down move through `#L`
options, and Escape ends the chat. Notices are small centered modals with a
message, an optional field row, and pill buttons; they read no NX data.

Quests (`UIQuestLog`), World map (`UIWorldMap`), and Party (`UIParty`) use the
shell. Quest and party packets call `refresh()` and the `set_*` methods, which
only cache data; assets load in `update()`. Quests and Party place their list and
details (or controls) side by side from 460 CSS px of content width and stacked
below that. `ActionButton` (`IO/Components/ActionButton.h`) is the round,
labelled glyph button for panel actions; actions that do not apply (Create in a
party, Kick for a non-leader, Back at the world map root) are hidden and inert.
The world map's region art keeps its aspect inside the content rect, and the
non-functional search box and Auto-fly/Navi buttons were dropped. Covered by
`quest_map_party_panels_test`.

## Tests

Run the floating-window regression from the repository root:

```bash
./scripts/run_tests.sh -- -R ui_window
```

This self-contained test needs no NX assets, GPU, or Cosmic server. It exercises
the production `UIWindow` dispatcher with a small test control and stubs for the
surrounding UI. Checks cover pointer capture, grab offsets, child-control routing,
release outside the window, saved-position callbacks, and screen clamping after
resizing. Compile-time assertions verify that floating windows inherit `UIWindow`
while docked HUD elements do not.

`./scripts/run_tests.sh -- -R panel_shell` covers the shell's sizing, close,
tab, and one-panel rules without assets. The Menu, Game Options, and Quick
Slot cases are in the asset suites `hud_menu` and `quickslot_ui`; the Character
and Bag windows are in `character_stats` and `item_inventory`; Skills and Key
Config are in `skill_key_panels`; Shop, Storage, and notices are in
`npc_shop_storage`; NPC dialogue is in `npc_chat` and `npc_dialog`.

The Bag (`UIItemInventory`, opened by `INVENTORY`, `EQUIPS`, and the HUD Bag
button) draws the equipped slots of its `UIEquipInventory` member on the left and
the inventory grid on the right; equipped-inventory packets reach the member
through `get_equips()`. A click or tap on a slot opens the item popup
(`ItemCard`, `IO/Components/ItemCard.h`) with Drop and Use, Equip, or Unequip;
stacks drop through `UIEnterNumber`. Desktop double-click and drag still work.
`UIStatsinfo` is the Character window and `UISkillbook` the Skills window; its
Equip button and the quickslot cells' unbind badge save through
`UIKeyConfig::assign_quickslot_mapping` (an empty mapping clears a key).
`PanelScroll` (`IO/Components/PanelScroll.h`) is the shared row scroll and bar
for panels with long lists.

The case also runs in the default suite and native-test CI. When the local
toolchain is unavailable, use:

```bash
../docker/frontend/scripts/docker_run_tests.sh -- -R ui_window
```

The default local Debug run writes results to
`build/tests/native-Debug/reports/junit.xml`. See the
[testing guide](testing.md) for prerequisites, other build variants, and failure
logs. For panel artwork and layout diagnostics using real NX data, see
[UI layout tests](ui-layout-diagnostics.md#tests).
