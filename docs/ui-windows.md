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

In-game panels use `UIPanel` (`IO/Components/PanelShell.h`), a `UIWindow` with
the unified style: a rounded navy body, title, optional tab strip, round close
button, and a content rectangle. Menu, Game Options, the Quick Slot editor, and
the Character and Inventory panels use it; other windows adopt it in later slices.

- **Sizing:** full height of `UnifiedHudLayout::panel`, at most 640 CSS px wide,
  centered. Metrics are CSS pixels converted with `Constants::ui_pixels`, so the
  panel scales with the UI. The close button and tabs are 44 CSS px targets.
  Panels do not drag and ignore saved positions.
- **One panel:** constructing a panel or toggling one on closes the open panel
  through its `close()`. Activate panels with `emplace` or `toggle_active`, not
  `makeactive`. Toggling a panel off does not call `close()`.
- **Input:** the shell handles the close button and tabs, then `UIWindow` input
  and the `buttons` map. Escape press calls `close()`. Panels claim pointer input
  inside their bounds. Gameplay keys keep their existing routing.

To adopt the shell:

1. Derive from `UIPanel` and pass the title and tab labels to its constructor.
   End the constructor with `update_screen(Constants::viewwidth(),
   Constants::viewheight())`.
2. Place controls in `layout_content()` inside `content()`, which is in screen
   coordinates. `buttons` keep window-relative positions. Use `PanelButton`
   (`ROUND` icon cells, `TAB` text buttons) for 44 px targets.
3. Draw in `draw_content()`. `UIPanel::draw` is final and draws the chrome,
   the content, and then `buttons`.
4. Read NX art in `load_art()`, which runs once from the first `update()`.
   Never read NX data in the constructor, `update_screen`, or packet handlers.
5. Override `close()` to discard drafts, then call `UIPanel::close()`. Close
   paths (X, Escape, Cancel, another panel opening) all end there.
6. Delegate unhandled cursor input to `UIPanel::send_window_cursor` and
   `UIPanel::remove_window_cursor`. Override `tab_changed` for tabs; read the
   current tab with `selected_tab()` and switch with `select_tab()`.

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
and Inventory panels are in `character_stats`, `equip_inventory`, and
`item_inventory`; Skills and Key Config are in `skill_key_panels`.

Character is two classes sharing one tab strip: `UIEquipInventory` (Equipment
tab, opened by `EQUIPS`) and `UIStatsinfo` (Stats tab, opened by `CHARSTATS`).
Selecting the other tab sends that menu action, which closes this half and opens
the other. `PanelScroll` (`IO/Components/PanelScroll.h`) is the shared row
scroll and bar for panels with long lists.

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
