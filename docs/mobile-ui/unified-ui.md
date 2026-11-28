# Unified game UI redesign

One in-game UI for every screen size and input, styled after MapleStory M
(MSM). It replaces the Classic, Modern, compact-mouse, and touch HUDs and
restyles every in-game window. Login, character selection,
character creation, Cash Shop, and MTS keep their original screens. This plan
replaces the earlier touch HUD redesign and refines the
[mobile UI rollout](README.md).

Slices 1–7 of the first pass landed on `unified-ui` at `7a73ff6`. A desktop
review found the style and sizing wrong, so this revision replaces its visual
design. Layout, input, quickslot, and panel-routing code from the first pass
stays.

## Decisions

| Topic | Decision |
| --- | --- |
| Style | MSM's two families: a frameless HUD over the game (white text and glyphs with a dark shadow, translucent dark fills only where needed) and light full-screen windows (slate header, light body, white cards, orange primary, steel-blue secondary). No gold except the level badge. All shapes and glyphs are our own code-drawn art; item, skill, map, NPC, and character art still come from the asset bundle. |
| HUD options | Classic and Modern, the HUD selector, and `kitty.hudStyle` stay removed. |
| Layout | One layout for all surfaces, derived from the usable UI rectangle and UI scale. Input changes only the bottom action area. |
| Touch | Large on-screen controls: floating joystick, Attack, Jump, Pick Up, contextual Talk, potion, and a skill arc. |
| Desktop | Keyboard movement and a paged 12-cell action bar (two rows of six) showing keybinds. |
| Windows | Full screen on every surface, one at a time. Two-view flows (Bag, shop, storage) are two panes of one window. |
| Status | Level badge replaces the portrait. |
| Minimap | Map name with two round buttons: minimap toggle (opens a minimap card) and world map. |
| Floating buttons | Party button (menu: Create, or Party / Invite / Leave) and Auto-Battle button wired to `Stage::toggle_autobattle()`. MSM's Auto-Join and Party Search have no v83 server support and are left out. |
| Drop and sell amounts | Quantity dialog with an MSM-style stepper for stacks. |
| Text | One shared helper centres text in a rect using real font metrics. No component computes its own text offsets. |

## Design tokens

Owned by `UIStyle`. Names are the code names; hex values are sampled from MSM
captures. Text colours extend `Text::Color` with new entries; existing entries
keep their values so the entry screens do not change.

| Token | Value | Use |
| --- | --- | --- |
| `HEADER` | `#415066` | Window header, dialog header |
| `NAV` | `#2B3646` | Window left navigation, segmented-control track |
| `NAV_TEXT` | `#AEB6C2` | Unselected navigation labels |
| `BODY` | `#F2F2F2` | Window body |
| `CARD` | `#FFFFFF` | Cards, right panes, tab strips |
| `WELL` | `#EAEAEA` | Icon wells, value fields |
| `SECTION` | `#DCDCDC` | Section bands |
| `SLOT` | `#DCDEE1` | Item slots |
| `DIVIDER` | `#D5D7DB` | Pane separators, tab strip baseline |
| `TEXT` | `#3A4252` | Body text on light surfaces |
| `TEXT_MUTED` | `#7A818B` | Secondary text on light surfaces |
| `ORANGE` / `ORANGE_EDGE` | `#EE7546` / `#C95A33` | Primary buttons, selection, accent values |
| `STEEL` / `STEEL_EDGE` | `#4C87B0` / `#3B6C8F` | Secondary buttons, toggles on, radios |
| `SLATE` | `#617A95` | Tertiary buttons |
| `DISABLED` / `DISABLED_TEXT` | `#C3C3C3` / `#F2F2F2` | Disabled buttons |
| `SELECTED` | `#F6C944` | Selected list card fill |
| `HUD_FILL` | `#1B202A` at 72 % | Chat, empty cells, quest rows, menus |
| `HUD_STRONG` | `#181D25` at 92 % | Menu drawer, minimap card, NPC band |
| `HUD_TILE` | `#1F2638` | Menu tiles, NPC choice rows |
| `HUD_BUTTON` | `#5B626C` at 85 % | Map-row round buttons |
| `HUD_TAB` | `#3F6FE0` | Selected HUD tab |
| `HP` / `MP` / `EXP` | `#F2542D` / `#0CAEFD` / `#7AC300` | Bars |
| `EXP_TEXT` | `#C6F07A` | EXP label |
| `TRACK` | black at 45 % | Bar tracks |
| `BACKDROP` | black at 50 % | Behind window cards and modal dialogs |
| `PARTY` | `#7DB52A` | Party button |
| `BADGE` / `BADGE_EDGE` | `#342017` / `#D8B25A` | Level badge only |

**Shape.** Radii: 6 for windows' inner cards and buttons, 4 for slots, chips,
and HUD fills, 3 for key chips. No outline borders on panels or buttons.
Buttons get a 2 CSS px darker bottom edge instead of a shadow.

**Type.** The client has 11, 12, 13, and 18 px fonts (UI px).

| Role | Font |
| --- | --- |
| Window title | `A18M` white |
| Section, emphasis, plate names | `A13B` |
| Body, list titles, chat | `A12M` |
| Button labels, tab labels | `A12B` |
| Captions, meta | `A11M` |
| Numbers on bars, counts, key chips | `A11B` |

HUD text is white with a 1 px dark shadow (draw twice, offset). Light-surface
text uses `TEXT` and `TEXT_MUTED`; accent values (levels, prices) use `ORANGE`.

**Sizes** are CSS px at the 1280 × 720 reference and convert with the existing
`ui_per_css` factor. Every interactive target is at least 44 × 44 CSS px on
touch; visible shapes may be smaller inside a larger hit box.

## Components

All live in `IO/Components/` and are the only way panels draw these elements.

| Component | Spec |
| --- | --- |
| `draw_text_in(rect, align)` | Centres a `Text` vertically on its glyph box (ascent and descent from the font), aligned left, centre, or right. Used by every label below. |
| Button | Height 36 (44 touch), min width 96, radius 6, label `A12B` white centred. Variants: primary `ORANGE`, secondary `STEEL`, tertiary `SLATE`, disabled `DISABLED` with no edge. Hover lightens 6 %; pressed darkens 10 %, drops the edge, and shifts 1 px down. |
| Round button | 28 diameter (visible), `STEEL` fill, white glyph at 55 % of the diameter. Disabled uses `DISABLED`. |
| Close | White ✕ glyph, 22, no background, hit box the header height. |
| Window frame | Fills the usable rect. Header height `clamp(11 % of H, 40, 64)`, `HEADER`, title left with 16 inset, optional header actions right-aligned before Close with 8 gaps. Body `BODY`. Optional left navigation and up to three panes. |
| Left navigation | Width `clamp(12 % of W, 96, 156)`, `NAV`. Rows `clamp(12.5 % of H, 40, 90)`, label `A12B` `NAV_TEXT` centred; selected row `ORANGE` fill, white label; locked rows show a lock glyph and stay muted. Chevrons at top and bottom when rows overflow. |
| Underline tabs | `CARD` strip 40 tall, equal-width tabs, label `A12B` `TEXT_MUTED`; selected label `ORANGE` with a 3 px `ORANGE` underline; optional count as an `A11M` caption at the tab's bottom right. |
| Segmented control | `NAV` track radius 6; selected segment `ORANGE`, white label; others `NAV_TEXT`. |
| Toggle and slider | Track 52 × 28, `STEEL` on, `#A0A4AA` off, white knob. |
| Stepper | `[-10] [−] [value] [+] [+10] [Max]`: grey `DISABLED` square buttons with white glyphs, value in a `CARD` field, clamped to its range. |
| Section band | `SECTION` fill, radius 6, height 36, label `A12B` `TEXT` at 10 inset. |
| List card | `CARD`, radius 6, padding 10, 1 px bottom shade. Icon well 48 `WELL` radius 4. Title `A12M` `TEXT`; meta line `A11B` `ORANGE` (for example "Lv. 3"); second meta `A11M` `TEXT` ("Max Lv. 20"); actions right-aligned and vertically centred. Text clips to the card; descriptions take one line with an ellipsis. |
| Item slot | 52 square, `SLOT`, radius 4, icon centred, count `A11B` white with shadow at bottom right, selected 2 px `ORANGE` inset. |
| Value chip | `#E1E1E1` radius 4, `A11B` `TEXT`, optional leading glyph. Header chips use black at 22 % with white text. |
| Key chip | Min 14 × 14, `#1B202A` at 90 %, radius 3, `A11B` white. Sits on a cell's top-right corner, overlapping by 3, never over the icon centre. |
| Dialog | Centred card, width `min(80 % of W, 720)`, header 56 with centred title and Close, `BODY` body, footer with one centred primary button (plus a secondary on its left when needed). `BACKDROP` behind it. Used for notices, confirmations, quantity, invites. |
| Toast | `HUD_FILL` band at the top centre, `A12M` white, fades after 3 s. |

## Gameplay HUD

```text
 [Lv]  Name                              ☰  ▣  ✎  ◆       icon row
 [34]  HP ▓▓▓▓▓▓░░  1,204                Henesys  (▦)(◍)  map row
       MP ▓▓▓▓░░░░    530                          (🤝)    party button
 Buffs                                   [minimap card when toggled]
 [Quests][–]
 ▌Lith Harbor  Talk to Olaf  ›

                              Playfield

 ⌃ latest chat line          (AUTO)      [Ctrl][Alt][Q][W] … 12 cells
 EXP 62.40%
 ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━
```

- **Level badge:** 44 × 52 shield, `BADGE` fill, 2 px `BADGE_EDGE`, "Lv"
  `A11M` above the level `A18M`, both white.
- **Name and bars:** name `A12B`. HP bar 180 × 8 and MP bar 180 × 6 on
  `TRACK`, radius 3. Values `A11B` right-aligned at each bar's right end,
  centred on the bar. No panel behind the block.
- **Buffs:** 24 px icons in a row under the bars, no frames.
- **Quest tracker:** 260 wide. A `HUD_TAB` chip "Quests" and a 24 px
  `HUD_FILL` collapse button with a chevron glyph on one row. Rows fade from
  `HUD_FILL` to transparent left to right, region `A11M` muted, objective `A12M`
  white, `›` glyph at the right, 2 px `ORANGE` stripe on the hovered or first
  row. Collapsed shows the tab row only.
- **Icon row (top right):** Menu, Bag, Quests, Cash Shop as bare 28 px white
  glyphs with shadow in 44 hit boxes, key chips at their top left.
- **Map row:** map name `A12B` white with shadow, right-aligned, ellipsis when
  long; then two 32 px `HUD_BUTTON` round buttons: minimap toggle and world
  map. While the minimap card is open, the toggle shows ✕.
- **Minimap card:** under the map row, right-aligned, `HUD_STRONG` radius 6,
  6 inset, width up to 300, height from the map's aspect ratio up to 160.
  Nothing overlays the map image.
- **Party button:** 40 px `PARTY` circle with a white people glyph under the
  map row. Opens a column of `HUD_FILL` buttons (120 × 32, `A12B` white) to its
  left: **Create** when solo; **Party**, **Invite**, **Leave** in a party.
  Party opens the Party window; Invite opens an invite dialog.
- **Auto-Battle button:** 44 px `HUD_FILL` circle lettered AUTO over BATTLE
  (`A13B` scaled with the circle by `draw_text_scaled_in`). On draws a 2 px
  `ORANGE` ring and `ORANGE` lettering. Desktop: left of the
  action bar. Touch: left of the potion and page buttons. A rejected toggle
  shows the existing failure message as a toast. Manual input stopping
  auto-battle updates the button.
- **Chat:** collapsed bar 360 × 28 (44 tall on touch), `HUD_FILL` radius 4,
  `⌃` glyph in a square at the left, latest message `A12M` white or the
  placeholder in muted text, centred vertically. Expanded tray: same width,
  200 tall, grows upward, composer in its bottom row.
- **Desktop action bar:** 12 cells of 40 in two rows of six with 4 gaps; the
  page arrows span both rows. Filled cells show the
  icon only, with cooldown sweep and count. Empty cells are `HUD_FILL` radius 6
  with a white plus glyph. Action bindings (Attack, Jump, Pick Up, NPC Chat)
  use our glyphs on `HUD_FILL`, never `KeyConfig` art. Key chips on every cell.
  Page arrows are chevron glyphs; page dots sit under the bar.
- **Touch controls:** layout unchanged. Buttons are `HUD_FILL` circles with
  white glyphs; Attack 72, Jump 56, others 44.
- **EXP:** 3 tall full-width `EXP` line on `TRACK` at the bottom. Above it on
  the left, "EXP 62.40%" in `A11B` `EXP_TEXT` on a 16-tall strip fading from
  black 55 % to transparent.

## Windows

Every window uses the window frame and covers the HUD while open. Gameplay
input stays blocked. The class keeps its data, packets, and callbacks; only
layout and drawing change.

| Window | Layout |
| --- | --- |
| Menu | Not full screen: right drawer, width `clamp(40 % of W, 300, 520)`, `HUD_STRONG`. Top row of glyph buttons and Close. A 4-column grid of `HUD_TILE` tiles (glyph 28 over an `A11M` white label, key chip top left); the typed build adds Channel, Buddies and Guild tiles. Bottom row of system glyph buttons (Options, Keys, Quit). |
| Bag | Header "Bag", mesos chip. Left pane (`BODY`, 55 %): equipped slots in two columns on each side of the character preview, name and level above it. Right pane (`CARD`, 45 %): underline tabs Equip, Use, Setup, Etc, Cash with counts; slot grid (5 columns, scrolls); footer with a slots-used chip and Sort. Replaces the separate equipment and inventory windows; `I` and `E` open it. |
| Item popup | Card over the right half of the Bag (the left half dims): `HEADER` top with the icon slot, name, and count; `BODY` with requirement lines, a divider, and the description; action row with equal-width buttons, Drop secondary and Use or Equip primary. An equippable item shows the equipped item's card on the left for comparison. Desktop double-click and drag keep working. |
| Quantity | Dialog with the item, stepper, and Cancel plus a primary action (Drop, Sell, Buy, Store, Retrieve). Single items skip it. |
| Character | Header "Character", AP chip. Left column: stat groups (Base, Attack, Defense, Other) as grey cards with `›`; the selected one is `NAV` with white text. Middle: stat rows (label left, value right, `DIVIDER` lines), with a round `+` on base stats while AP is available. Right pane: preview on a soft backdrop, name `A13B`, "Lv. 34" in `ORANGE` plus job, fame and guild chips. |
| Skills | Header "Skills". Left navigation: job tiers (Beginner, 1st–4th); tiers not yet reached are locked. Middle pane: the current 12 quickslot cells with key chips (a cell's ✕ unbinds it) and a Skill Points chip. Right pane: underline tabs Active and Passive; list cards with icon, name, "Lv. 3", "Max Lv. 20", **Equip** (secondary, active skills, binds to the first free cell) and **Level Up** (primary, needs SP) or a disabled **Max**. |
| Quests | Left navigation: In Progress, Available, Completed. List pane of cards (title, region, progress). Detail pane (`CARD`) with description, requirements, and rewards. |
| World map | Header "Map" with a region chip. Left navigation: regions. Centre: the map image on a radius-6 card with our markers. Right pane (`CARD`): selected map name and what the client already knows about it (NPCs, monsters). No teleport or directions. |
| Buddies | Typed build. Header "Buddies" with the capacity at the right. Request cards (Accept, Decline), then buddy cards by group with the channel or Offline, Delete on the selected one. A status line, then name and group fields with Add. |
| Guild | Typed build. Header "Guild" with members over capacity at the right. A card with the guild name and notice, then member cards (name over rank title, level, channel or Offline); the selected member offers Promote, Demote and Expel as the viewer's rank allows. A status line, then the invite field with Invite (leader, jr. master) and Leave (not the leader). Outside a guild: the pending invitation card (Accept, Decline) and a guild-name field with Create. |
| Party | Header "Party". Member cards (name, job, level, map, HP bar, leader glyph). Footer: Invite (name field and button), Leave, and for the leader Kick and Make Leader on the selected member. Received invites open a dialog with Accept and Decline. |
| Options | Left navigation: Game, Keys, Sound, Graphics. Content uses section bands, toggles, sliders, and segmented controls. Keys hosts the key config. |
| Shop | Header "Shop", mesos chip. Left pane: merchant list cards (icon, name, price in `ORANGE`, Buy). Right pane: Bag tabs and grid; selecting an item offers Sell. Buy and Sell use the quantity dialog. |
| Storage | Same pairing: storage grid left, Bag grid right, mesos fields, Store and Retrieve through the item popup and quantity dialog. |
| NPC dialogue | Not a frame: full-width band sized to its content (up to 60 % of H; longer pages scroll): a solid `HUD_STRONG` region whose top sits at least 12 CSS px above the first text line, with a 32 CSS px fade above it. NPC sprite in a left column (25 %, max 220); name plate 160 × 32 `#1F2641` radius 4 centred under it, name `A13B` white. Text `A13M` white beside the column, width up to 70 % of W. Choice rows `HUD_TILE` 36 tall with an `ORANGE` stripe on hover. Buttons bottom right: affirmative (Next, Yes, Accept, OK) primary, negative or back (Prev, No, Decline) secondary. End Chat is a small `HUD_FILL` chip with ✕ at the band's top right. |
| Notices | Dialog. |

## Implementation notes

- **Keep:** `UnifiedHudLayout`, `QuickslotModel`, `PanelShell` routing and
  the one-window rule, `UIStyle` generated textures, `UIIcons` glyphs, the
  touch layout, and all input and packet paths.
- **Change:**
  - `UIStyle` palette to the tokens above.
  - `Text::Color` gains `SLATE`, `MUTED`, `ACCENT`, `EXP_GREEN`.
  - A shadowed draw for HUD text and glyphs.
  - `PanelShell` sizes every window to the usable rect and gains the components above.
  - `UnifiedHudLayout` gains the badge, map row, minimap card, party button and menu, and auto-battle rects, and drops the portrait.
- **Remove:**
  - The portrait renderer.
  - The navy-and-gold panel style.
  - The text "-" and "+" toggles.
  - `KeyConfig` icons on the action bar.
  - Per-component text offset maths.
  - The fixed 640 px panel width.
- **Merge:** `UIEquipInventory` and `UIItemInventory` drawing into the Bag
  window; both keep their packet handling.
- **Reference captures** stay outside the repository (third-party art). Agents
  receive cropped captures by path.
- **Zoom (Revision 2):** `UI::change_state` turns on `Constants::zoom_game_ui`
  for the login and game states (the Cash Shop keeps `fit_shop_ui`). The zoom is
  `Constants::ui_zoom_for`; `Constants::ui_per_css()` is the one UI-per-CSS
  ratio (1.25 in every zoomed game view) and `ui_pixels` uses it, so code never
  divides `viewwidth()` by `csswidth()` itself. World scale, pointer mapping,
  and usable insets are unchanged; the cursor draws at
  `Constants::unzoomed_scale()` to keep its on-screen size.
- **Text (Revision 2):** advances come from the 6× raster
  (`TextDensity::RASTER_SCALE`) and stay fractional through
  `TextLayout::build` and `GraphicsGL::drawtext`; `Text::Layout` widths and
  caret advances round to whole pixels.
- **Input (Revision 2):** `CursorRouter` routes game pointer events. A covered
  element loses its hover, the top one keeps it, and the element that handled
  a press keeps the rest of it; once that element closes, the press reaches
  nothing else.

## Revision 2

A review on 2026-11-26 found the windows sparse and small next to MSM, which
scales its UI with the screen and fills it. These decisions replace any
conflicting text above.

| Topic | Decision |
| --- | --- |
| Scale | In game, the UI lays out as if the CSS viewport were at most 640 × 360: `zoom = max(1, min(css_w / 640, css_h / 360))`, and CSS-pixel metrics (`ui_pixels`, UI-per-CSS ratios) scale with it. A 1920 × 1080 desktop gets an 800 × 450 UI, the same proportions as a 568 × 320 phone (710 × 400). Login, world and character screens and the Cash Shop keep today's scale. The mouse cursor keeps its on-screen size. |
| Text | Glyph advances keep their fractional width; the glyph raster covers zoom × density (6×). |
| Fill | Content sizes come from the space a window gets: grids derive the slot size from the pane width and column count, list cards and rows use the proportions below, and no content floats as a small island in empty space. An empty list shows a centred message. |
| Proportions | For a 450-tall UI: header 53; navigation 12 % of W (at least 96) with 56-tall rows; underline tab strip 45 with the count as a small caption after the label; list cards 72–80 tall with a 60 px `SLOT` icon tile, an `A13B` title and `A12M` meta lines, actions bottom right (80 × 28; 44 CSS on touch); grids of 5 columns with 6 px gaps; padding 8–12; footer bars 44. |
| HUD | The top-right icon row has no key chips. The Auto-Battle button always reads AUTO over BATTLE; its colour shows on or off. Desktop draws HUD shapes at 80 % of these metrics (`Constants::hud_pixels`, `DESKTOP_HUD_SCALE`); the level badge and the EXP label strip keep full size to fit their text, and touch keeps 44 px targets. |
| Bag | As MSM's bag: the left pane is filled by two slot columns on each side of a character column (level, name, preview, Cash toggle), slots sized so five rows fill the pane height. The right pane's grid fills its width, and its footer holds the slot count chip, Sort, and Gather. |
| Skills | As MSM's skill window: the middle pane is a `WELL` card with the Skill Points chip and the quickslot cells as large round slots with key chips and ✕. Right list cards show the icon tile, name, "Lv. N" in `ORANGE`, "Max Lv. M", an "Equipped" pill when bound, and Equip / Level Up (or a disabled Max) bottom right. Selecting a card expands it in place with the description and a current → next level stat table. |
| Options → Keys | MSM's control settings: two-column rows of action name and key button, grouped in the navigation; select a key button, then press a key to rebind. No keyboard picture. |
| Bugs | Hovering a button plays its hover sound once. A press that closes a window never reaches what is beneath it. |

## Revision 3

A review of MSM's mobile client on 2026-11-27 (screen recording and captures) found
three gaps: windows read as full-screen sheets instead of cards over the game,
titles, navigation and button labels are 20–40 % smaller than MSM's, and several
windows (Character, Quests, Bag, Skills) lay out their content differently. These
decisions replace any conflicting text above. Metrics are CSS pixels through
`Constants::ui_pixels` unless they say otherwise.

### Shared by desktop and touch

| Topic | Decision |
| --- | --- |
| Window frame | Every `UIPanel` is a card centred in `Constants::usable_ui()`: height `H − 2 × 2 % H`, width `min(W − 2 × 5 % W, 1.78 × height)`. The game and HUD stay drawn behind a `BACKDROP` dim (black 50 %) that covers the usable rect. A press on the backdrop is consumed and closes nothing; Escape and ✕ still close. The card has square corners and keeps the header, navigation, tabs and body layout of `PanelFrame`, computed inside the card. The menu drawer, NPC dialogue band and `DialogFrame` dialogs keep their own frames. |
| Typography | Four roles drawn with real fonts scaled through `draw_text_scaled_in` (no new font sizes): **Title** `A13B` at 17 CSS px glyph box, white, left in the header; **Nav** `A13B` at 12, `NAV_TEXT` or white when selected; **Button** `A13B` at 12, centred; **Tab** `A13B` at 12. Body text, list titles and table rows keep `A12M`/`A13B` unscaled. `draw_text_scaled_in` gains an alignment so titles and nav rows can align left. |
| Header | 11.5 % of the card height (min 40). Title inset 16. Close is a header-height square with a 20 CSS px ✕. |
| Navigation | 17 % of the card width (min 96), rows 12 % of the card height (min 40); selected row `ORANGE` fill. A locked row shows the lock glyph and its unlock level ("Lv. 30") in `NAV_TEXT`. |
| Buttons | Primary `ORANGE`, secondary `STEEL`, disabled `DISABLED`; height 34 (44 on touch), Button-role label. |
| Selection | A selected list card fills `SELECTED` (`#F6C944`) instead of an outline; its text stays `TEXT`. |
| Toasts | `UIStatusMessenger` toasts become white rounded bubbles (`CARD`, radius 12, soft shadow) with `TEXT` in `A12M`, centred under the notification area. |
| EXP strip | "EXP 62.40%  Ch. 3": the channel follows the percentage in the same label. |

### Windows

| Window | Layout (both platforms) |
| --- | --- |
| Character | Header "Character Stats". Three columns: **left** grey category buttons (`SECTION`, radius 4, `›` glyph, selected `NAV` with white text): Abilities, Attack, Defense, Other. **Middle** (42 %): the category's rows as a striped table (row 7 % of body height, label left `A12M`, value right `A13B`, alternate rows `WELL`), round `+` beside STR, DEX, INT and LUK while AP > 0 and an "AP N" chip above the table. **Right** (35 %): a `CARD` with the character preview on a soft gradient, name `A13B`, "Lv. N Job" with the level in `ORANGE`, and a summary box with the damage range and fame. |
| Quests | Left navigation In Progress, Available, Completed. **Middle**: quest cards (white, radius 6, 13 % of body height) with a muted tag line ("[Area]" or the category) over a bold title; the selected card is `SELECTED`. **Right** (35 %): the character preview, a band with the quest title, "Starting Lv." with the level in `ORANGE`, a "Rewards" row of reward tiles (icon over a dark count strip: EXP, mesos, items, from the quest's act data the client already reads; none shows "No rewards listed"), and Forfeit (secondary) and Track (primary) at the bottom. Empty lists show the centred empty message. |
| Bag | Empty equipment slots draw a faint code-drawn outline of their item type (cap, face, eye, earring, pendant, ring, cape, top, bottom, overall, glove, shoes, shield, weapon, belt, medal, shoulder, pocket) in `TEXT_MUTED` at 35 % instead of text labels. Equipment slots are the same size as inventory cells. The inventory tabs are glyphs (Equip sword, Use potion, Setup chair, Etc box, Cash star) with the count as a caption. Level and name sit above the character. |

### Platform-specific

| Topic | Desktop | Touch |
| --- | --- | --- |
| Skills well | The 12 quickslot cells in three rows of four, in quickslot order, with key chips (two rows of six left the well mostly empty). | The HUD's battle layout in miniature: the attack button outline (not bindable) with the page's skill cells on its arc, scaled into the well from `UnifiedHudLayout::compute` on the usable rect with `touch = true`, plus page dots for the 12 cells. |
| Joystick | — | A faint ring (white 25 %, 3 px) with a translucent knob; no solid base. Sizes and places: [Revision 3.2](#revision-32-touch-proportions). |
| Chat | Unchanged bar at the bottom left. | A bar between the joystick and the action cluster, right of Auto-Battle, showing the latest line; tapping opens the tray. The round chat button goes away. Sizes: [Revision 3.2](#revision-32-touch-proportions). |
| Action cluster | — | As MSM (CSS px): Attack and Jump circles side by side at the bottom right, 4 apart, Jump at the right edge. Four round skill cells of 48 sit about 80 from Attack's centre at 198°, 152°, 106° and 62° (counter-clockwise from the right, lowest first); Attack rises until the lowest cell ends on the action bottom. The arc pages through every quickslot four at a time. A round swap button right-aligned over Jump turns one page per tap, with the page dots above it; it is the arc's only page control. Sizes, Auto-Battle and Talk: [Revision 3.2](#revision-32-touch-proportions). |
| Item row | — | Four square item cells (radius 6, `HUD_FILL`) 25 above the arc. Cells show the quickslot model's item mappings first, then empty slots; no new bindings or packets. Sizes and places: [Revision 3.2](#revision-32-touch-proportions). |

### Revision 3.2 touch proportions

A comparison with MSM on an iPhone (844 × 390 CSS px, 47 px side insets, a
21 px home-indicator inset) on 2026-11-27 set the touch HUD's sizes. These CSS
px values go through `px()` like the rest of the layout and replace any
conflicting touch text above. The desktop HUD is unchanged.

| Topic | Touch |
| --- | --- |
| Edges | The HUD hugs the safe area: a 2 px side edge, and the level badge on the usable top. Touch keeps the canvas top (UI y = `-VIEWYOFFSET`) as the usable top unless the browser reports a top inset. |
| EXP | The bar (4 tall; desktop 3) spans the whole screen width at the screen's bottom, through the side and bottom insets. The "EXP 83.79%  Ch. 8" label sits on it from the left safe inset, also inside the bottom inset. Every control stays above the label. |
| Icon row | Four glyphs (30) on a 32 pitch on a `HUD_FILL` band 38 tall that reaches the screen's top and right edges; the band starts 4 left of the first icon. No compact variant: the map row never joins the icon row. |
| Map row | Right-aligned 4 below the band: the map name, then two 21 circles 4 apart. The party circle (25) sits 4 below them, right-aligned; its menu opens to its left. |
| Action cluster | Attack and Jump 70, Jump 4 inside the right safe inset. Skill cells 48 on the arc; the lowest cell ends 4 above the EXP label, so Attack and Jump sit about 18 above it. The swap button is a 25 circle right-aligned with Jump, 4 above it, with its dots above. |
| Item row | Four 38 cells, 4 apart, right-aligned with Jump; when the party button reaches the row, the row sits on its left instead. No Pick Up button: looting is automatic. |
| Talk | 44, drawn only near an NPC, left of the arc's second cell and centred on it, clear of the item row, the bottom row and the joystick. |
| Bottom row | The joystick zone (its ring, two thirds of it, is 140 across) centred 125 from the left safe edge and 110 above the usable bottom. Auto-Battle (32) sits immediately left of the chat bar (195 × 20 visible, 32 hit); both are bottom-aligned with the lowest cell and centred between the zone and the arc. When the row runs short (568 × 320), the chat keeps 88 and the zone moves left, then narrows. |
| Hit boxes | Attack, Jump and the skill cells keep 44-px-plus targets; item cells hit at least 40 by taking half of their gaps. Smaller buttons draw at the sizes above (`UnifiedHudLayout`'s `*_face` rects) and grow their hit boxes into the gaps around them, a pixel short of their neighbours; the icon row hits the full pitch and band height. |

### Slices
Each slice owns its files; shared files change only in small hunks listed in the
report. Wave 2 starts from the merged result of wave 1.

| Slice | Wave | Scope | Owns |
| --- | --- | --- | --- |
| F Frame and type | 1 | Window card, backdrop input, typography roles, header, navigation, buttons, toasts, EXP channel label. | `PanelShell.*`, `TextFit.h`, `UIStyle.*` (tokens), `UIStatusMessenger.*`, `UIPlayerStatus.*` (EXP label), their tests |
| B Bag | 1 | Slot outlines, equal slot size, tab glyphs, level and name placement. | `UIItemInventory.*`, `UIEquipInventory.*`, `EquipInventoryLayout.h`, new glyphs in `UIIcons.*`, their tests |
| H Touch HUD | 1 | Joystick ring, bottom-centre chat bar, item row. | `UnifiedHudLayout.h` (touch branch), `UITouchControls.*`, `UIChatBar.*`, their tests |
| C Character | 2 | Character Stats layout. | `UIStatsInfo.*`, `character_stats` tests |
| Q Quests | 2 | Quest cards and detail pane. | `UIQuestLog.*`, quest tests |
| S Skills | 2 | Platform skill well. | `UISkillBook.*`, `skill_key_panels` tests |

## Work order

| Round | Scope | Owner |
| --- | --- | --- |
| R1 Foundation | Tokens, text colours, `draw_text_in`, shadowed draws, window frame and all components, layout rects for the new HUD pieces, portrait removal. Unit tests for centring maths and window and HUD rects at 568 × 320, 1280 × 720, and 1920 × 1080. | One agent (Opus), coordinator review with ChromeDriver before R2 |
| R2a HUD | Badge and bars, quest tracker, icon row, map row and minimap card, party button and menu, auto-battle button, chat, action bar, touch restyle, EXP. | Agent |
| R2b Character windows | Bag with item popup and quantity dialog, Character, Skills. | Agent |
| R2c Other windows | Menu drawer, Options and keys, Quests, World map, Party and invite dialog, Shop, Storage, NPC dialogue, notices. | Agent |
| R3 Review | Coordinator checks every window and HUD state with ChromeDriver at 1280 × 800, 1920 × 1080, and 568 × 320 touch beside the references, then fixes. Real-phone check before sign-off. | Coordinator |

R2 agents run in Claude Code worktrees (at most three), merge through the
coordinator, and each gets the token table, its component specs, and its
reference crops. A window is not done until the coordinator has seen it at all
three sizes.

## Verification

- Focused native tests: centring helper (odd and even heights, each font),
  window frame rects at the three sizes, HUD rects without overlap, quantity
  stepper bounds, auto-battle button state when toggling succeeds, fails, and
  is stopped by manual input, and party menu items for solo and party states.
- WASM build, local deploy on :18001, ChromeDriver inspection at the three sizes
  including hover, pressed, disabled, open and collapsed states.
- Update [docs/frontend.md](../../../docs/frontend.md) and
  [ui-windows.md](../ui-windows.md) when R2 lands.
