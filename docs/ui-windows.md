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
as the window card from [the unified UI spec](mobile-ui/unified-ui.md#revision-3)
over a `BACKDROP` dim: a `HEADER` band with the title and a bare Close glyph,
optional left navigation or underline tabs, and a light `BODY`. Menu, Game Options, the Quick Slot editor,
Character, Inventory, Skills, Key Config, NPC Shop, Storage, Quests, World map,
and Party use it.

- **Sizing:** every panel is a square-cornered card centred in
  `Constants::usable_ui()`: height `H − 2 × 2% H`, width
  `min(W − 2 × 5% W, 1.78 × height)`. `PanelFrame::compute` owns the rects inside
  the card: header 11.5% of its height (at least 40), Close a header-height square
  with a 20 px glyph, navigation 17% of its width (at least 96) with rows 12% of
  its height (at least 40), and a 40 px tab strip (44 on touch). The menu drawer
  overrides `centred_card()` to keep the frame on the whole usable rect. Metrics are
  CSS pixels converted with `Constants::ui_pixels` (ratio `Constants::ui_per_css()`).
  In game the UI zooms as if the CSS viewport were at most 640 × 360, so a
  1920 × 1080 desktop lays out 800 × 450 UI pixels and a 568 × 320 phone
  710 × 400, both at 1.25 UI pixels per CSS pixel. Size content from the rects
  you get. Panels do not drag and ignore saved positions.
- **One panel:** constructing a panel or toggling one on closes the open panel
  through its `close()`. Activate panels with `emplace`, `toggle_active`, or the
  protected `open()` (used by packet-opened panels), not `makeactive`. Toggling a
  panel off does not call `close()`.
- **Input:** the shell handles the close button and tabs, then `UIWindow` input
  and the `buttons` map. Escape press calls `close()`. A panel's bounds cover the
  canvas: the backdrop claims every press outside the card and closes nothing, so
  nothing beneath (HUD, touch controls, world) receives it. Gameplay keys keep
  their existing routing.
- **Type:** `TypeRole` (Revision 3) draws A13B labels scaled to a glyph box of
  17 CSS px for window and dialog titles and 12 for navigation, buttons, and tabs,
  shrunk to fit their rect. `draw_text_scaled_in` takes an alignment for this. A
  `NAV` row's caption (`set_tab_caption`, such as a locked row's "Lv. 30") sits
  above its label; a `TAB` caption is the count after the label.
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

Menu is a right drawer, not a full-screen frame: `UIMainMenu` overrides `draw_frame()`
and lays a `HUD_STRONG` drawer (`clamp(40% of W, 300, 520)` CSS px) over the right of the
usable rect, with Cash Shop and Trade glyphs beside Close, a four-column tile grid with key
chips (desktop), and Options, Keys, and Quit glyphs along the bottom. A tap outside the
drawer closes it. The typed build adds a ninth tile, Channel, which opens `UIChannel`: one
button per channel in the sign-in list (rows of four, more columns when rows run out), the current
channel disabled, and a status line. A press sends `ChangeChannel` through `Net/Channel.h` and
disables every button until the Handoff replaces the field or `ChannelChangeRejected` re-enables them
with its reason, which is also printed as a red status line. A tenth typed tile, Buddies (also the
`BUDDYLIST` key, R by default), opens `UIBuddyList`: request cards with Accept and Decline, then buddy
cards sorted by group with "Group - Channel N" or "Offline", Delete on a selected buddy, the
capacity in the header, a status line, and name and group fields with Add (an empty group sends
"Default Group"; a listed name moves that buddy). It reads `game::SocialState`, the owner's
`OwnerSocial` sections that `TypedField` applies from the snapshot and `owner_social_changed`,
and refreshes when its revision changes. Commands go through `Net/Buddy.h`; `BuddyCommandResult`
replaces the status line with the success text or the refusal reason. An eleventh typed tile, Guild
(also the `GUILD` key, G by default), opens `UIGuild`. Outside a guild it lists the pending invitation
(Accept, Decline) and a guild-name field with Create. In a guild it shows the name and notice, member
cards with "Title - Lv. N - Channel N" or "Offline", the member count over the capacity in the header,
Promote, Demote and Expel on the selected member as the viewer's rank allows (the leader on anyone
else within ranks 2-5, a jr. master on ranks 3-5 within ranks 3-5), and a footer with the invite field
and Invite (leader and jr. master) and Leave (everyone but the leader). It reads the guild section of
`game::SocialState`. Commands go through `Net/Guild.h`; `GuildCommandResult` sets the panel's status
line and prints a status line, red for a refusal. A newly arrived invitation also opens a `UIYesNo`
(Join, Decline). The player menu's Guild Invite entry invites that character. In a guild the panel has
Members, Board and Settings tabs (none outside one). Opening Board lists page 1: the notice thread first, then up to
ten thread cards ("Author - date - N replies") with Prev, "Page N / M", Next and New Post. A tapped card opens the
thread: title, author and date over the wrapped body, reply cards, a reply field with Reply, Back, and reply pages when
there are more than 64. Edit and Delete (confirmed) show on a thread, and Delete on a selected reply, for its author,
the leader and jr. masters. New Post and Edit open the editor: title, a one-line message, the three Basic icons and,
for a new post by the leader or a jr. master, a notice toggle; Cancel returns. Settings (leader and jr. master) shows
the notice field with Save; the leader also gets a segmented control with Titles (five 4-12 character fields), Emblem
(a `GuildMark.img` preview with background, background color, mark and mark color steppers, and Save) and Guild (Add 5
Slots up to 200, and Disband after a `UIYesNo`). Board results replace `SocialState::board()`; refusals set the status
line with the action's text. A twelfth typed tile,
Messenger (the speech-bubble glyph; also the `MESSAGE` key, unbound by default), opens `UIMessenger`.
Outside a room it lists the pending invitation (Join, Decline) and Open. In a room it shows three seat
plates (name and "Channel N", or "Open seat"), the room's chat lines newest last, a status line with the
open seats, the invite field with Invite while a seat is open, Leave, and the chat field with Send.
Closing the window keeps the room. It reads the messenger section of `game::SocialState` and the
room's last 64 lines (`messenger::lines()`). Commands go through `Net/Messenger.h`;
`MessengerCommandResult` sets the panel's status line and prints a status line, red for a refusal. A
newly arrived invitation also opens a `UIYesNo` (Join opens the window). While the window is hidden,
room lines also print as "[Messenger] Name: text". A thirteenth typed tile, Monster Book (the open-book glyph;
also the `MONSTERBOOK` key, unbound by default), opens `UIMonsterBook`: navigation rows Chapter 1-8 and Special (the
card ID's thousands digit, as `UIWindow.img/MonsterBook/LeftTab`) captioned with their collected count, the book level
and counts, the cover ("Cover: <monster>"), the chapter's cards as slots with their level (copies, 1-5) and the cover
outlined, and a footer with the selected card's name and level beside Clear Cover and Set Cover. It reads the owner's
`Monsterbook` (`Character/MonsterBook.h`), which `TypedField` fills from the snapshot and `OwnerMonsterBookChanged`.
The cover command goes through `Net/MonsterBook.h`, one at a time; `MonsterBookCoverResult` sets the status line and
prints a status message, red for a refusal. A changed book prints "Monster Book: <card> (N/5)" for each new or raised
card and plays the card-gain effect. A fourteenth typed tile, Mailbox (the envelope glyph), opens `UIMailbox` and reads
the mailbox (`OpenMailbox`). Received lists the pending parcels ("From <sender>", item and count or "Mesos", mesos, the
UTC date and the note), then the Cash Shop gifts still in the Cash Inventory (no actions; Take collects them in the Cash
Shop); a selected parcel enables Claim, Send Back and Delete (Delete asks first). Send holds the recipient field beside a
mesos button (`UIEnterNumber`, up to the balance), the note field, the item line, the cost line (mesos plus the trade fee
and the 5,000 meso delivery fee, red when above the balance) and Send, beside the shared Bag pane with the bag tabs as a
segmented control in its footer; the selected slot is the item (a second press takes it off), and a stack asks how many.
Commands go through `Net/Mailbox.h`, one at a time, each but `OpenMailbox` with a fresh operation ID; an accepted
`MailCommandResult` replaces the list and a refusal keeps it, both shown in the header note and a status line.
`MailArrived` prints a yellow status line and reloads an open mailbox. A fifteenth typed tile, Family (the tree glyph;
also the `FAMILY` key), opens `UIFamily`. In a family it has Chart and Entitlements tabs (no tabs outside one). The
Chart band shows the family name, the owner's reputation ("Reputation N / total - N today"), the precepts and, while
married, the spouse ("Spouse Name - Channel N" or "Offline", named when the pedigree lists them) over the pedigree chart
in the server's v83 order (leader, the owner's senior's senior and senior, the owner, co-junior, juniors and their
juniors), each card indented by generation with "Relation - Lv. N - Rep N / total - Channel N" or "Offline", a crown on
the leader and an outline on the owner, and the member and generation counts in the header. A pending invitation shows
as a card with Accept and Decline and a pending summon with Go and Decline; while one chart card would not fit, the band
and then the invitation card give way. The footer has Found outside a family, Add Junior while fewer than two juniors
(a `UIEnterText` name), Precepts for the leader (a `UIEnterText` of up to 200 bytes) and Leave for any junior (after a
`UIYesNo`). Entitlements lists the eleven F23 entitlements as `PanelList` cards (name, reputation cost, "Once a day",
"Used today" or "Needs N more", description) under the reputation and the unexpired own and party rates ("Active: EXP
150% until HH:MM"; the panel refreshes when one lapses). Use, enabled for an unused and affordable selection, asks a
`UIYesNo` ("Spend N reputation on ...?") or, for Family Reunion and Summon Family, a `UIEnterText` member name. It
reads the family and marriage sections of `game::SocialState`. Commands go through `Net/Family.h`;
`FamilyCommandResult` sets the panel's status line and prints a status line, red for a refusal or an outage. A newly
arrived invitation or summon also opens a `UIYesNo` (Join or Go, Decline or Stay). The chat bar's typed-only Spouse tab
(also the `CHATSPOUSE` key) sends spouse chat; received lines print as "[Spouse] Name: text" and a refused line as
"You are not married." or "Your spouse is not online on this channel." A sixteenth typed tile, GM Tools (the shield glyph), shows only while the owner's GM level is at least 2 and opens
`UIGmTools` (see the player menu below); the Menu re-lays its tiles on every open. Options (`UIGameOptions`) and Key Config (`UIKeyConfig`) share the
navigation Game, Keys, Quick Slots, Hotkeys, Chat Keys, and Sound (`options_sections()`).
Game and Sound are section bands with full-width slider and toggle rows. The four key groups
are Key Config: two columns of action rows with key buttons. Select a key button, then press
a key (`UI::send_key` routes it to `assign_key`); the key's previous action loses it, Escape
cancels, and fixed keys (arrows, Enter, Escape) refuse. Quick Slots rows set each action-bar
cell's key (`Keyboard::place_quickslot_key`). Reset and Delete All stage defaults or an
empty keymap; Save sends the keymap and quickslot packets. Picking a key group in Options
commits it and sends `KEYCONFIG`; picking Game or Sound in Key Config closes it (asking to
save) and opens Options at that section. Looting is automatic, so there is no Pick Up row or
default key; a Pick Up binding in a saved keymap is kept and does nothing.

NPC Shop pairs merchant `PanelList` cards, each with its own Buy, with the Bag's tabs and a
`SlotGrid` (`IO/Components/SlotGrid.h`) with Sell and Recharge (stars and bullets on the Use
tab). Storage uses the shell tabs for a storage grid with Retrieve and Sort and the shared Bag
pane with Store, with mesos chips and Withdraw and Deposit above each grid. The Bag pane
(`IO/Components/BagPane.h`) is the "Bag" title with a mesos chip, the shown tab's `SlotGrid`, and
header and footer rows for its owner's buttons; it polls the inventory on `update()`, so it needs no
change hook, and a changed tab clears its selection. Packets only store
ids; names and icons load in the next `update()`. A tap selects; on desktop a second click
or a right click acts as before. Closing either panel sends its leave packet.

NPC dialogue (`UINpcTalk`) and notices (`UINotice`) are `UIWindow`s, not shell panels. NPC
dialogue is a full-width band across the bottom of `Constants::usable_ui()`, sized to its
content up to 60% of the height (`NpcDialogLayout::compute`), with a short fade above a solid
`HUD_STRONG` region that holds every part: the NPC sprite stands on
a centred name plate in a left column, text and `#L` choice rows scroll beside it, the
affirmative button (Next, OK, Yes, Accept) is primary at the bottom right with Prev, No, or
Decline secondary on its left, and End Chat is a chip at the top right. Packets store the
page; the next `update()` loads the sprite, expands macros, and lays it out. Enter confirms,
Up and Down move through `#L` options, and Escape ends the chat. Notices are `DialogFrame`
cards over a backdrop with a primary button (and a secondary on its left) and a header Close;
`UIEnterNumber` is the quantity dialog (item, `Stepper` with a typed value, Cancel, and the
action), `UIEnterText` the text dialog (one field of at most a byte limit, answered nonempty by the
action or Return; a `PASSWORD` entry is masked, and a `Secret` adds a masked `PanelField` below it
that may stay empty), and `UIYesNo` takes button labels and a title (party invites use Accept and
Decline).
Item data loads in `update()`.

The typed build opens `UIPlayerMenu` (`DialogFrame`, titled with the name) on a click or tap on
another character in the field. `Stage::send_cursor` gives NPCs the cursor first, then
`MapChars::find` tests `OtherChar::click_area` (the body above the feet and the name tag below).
Entries sit two to a row: Info sends `RequestCharacterInfo` and closes; Fame Up and Fame Down send
`GiveFame` and disable both until `FameResult`, whose text replaces the menu's status line and
prints as a status line, red for a refusal; Whisper opens the chat composer on `/w <name> `;
Party Invite calls `party::invite`; Trade sends `InviteToTrade` through `Net/Trade.h` and closes.
Report closes it and opens `UIReport` (below). The Add Buddy entry exists hidden (`ENTRIES` in
`UIPlayerMenu.cpp`). Escape and Close dismiss it.

`UIReport` (`DialogFrame`, "Report <name>") offers the six reasons as a `ChoiceGrid` (two rows of
three, or one row of six where two do not fit, as at 568x320), an optional details field and a
status line. Report sends `ReportPlayer` through `Net/Report.h` (no chat log: the server attaches
map chat) and disables itself until `ReportResult`: acceptance closes the dialog, a refusal stays
in red, and both print a status line. Cancel, Close and Escape dismiss it.

`UIGmTools` ("GM Tools", typed only) opens from a Menu tile shown while the owner's
`FieldSnapshot.owner_gm_level` is at least 2 (`gm_tools::shown()`; presentation only, the server
authorizes every command). Commands: a `ChoiceGrid` of the commands the level allows
(`gm_tools::COMMANDS`; item, meso and ban from level 3), an argument field hinted with the usage,
and Run (`RunAdminCommand`). Notice: the audience (`SegmentedControl`), a style `ChoiceGrid`, the
text field and Send (`SendAdminChat`). One command is pending at a time; `ChatCommandResult`
fills the status line, red unless completed, and command replies arrive as chat notices.

`trade::sync` follows `OwnerSocial.trade` whenever `TypedField` applies a trade section: a new
invitation opens a `UIYesNo` (Accept, Decline, titled Trade) that answers it, a room opens
`UITrade`, and a closed room hides it without a command. `UITrade` shows the partner's offer above
the owner's (a label row with the name, "- Confirmed" once locked, and the offered mesos, over a
`SlotGrid` of the stacks), Confirm and Cancel below, the state or the last reply in the header
strip, and the Bag pane beside them with Mesos (a `UIEnterNumber` up to the carried mesos) and
Offer (the selected whole stack; a second click offers on desktop). One command is pending at a
time. Offers stop once either side confirms or the owner has nine stacks; Confirm needs a partner
and carries a fresh operation ID. Cancel, Close and Escape send `CancelTrade` and hide.
Refusals and `TradeNotice` outcomes are status messages, red for a refusal or a failed settlement.

Game rooms are typed only. Play on an Omok set (4080000-4080011) in the Bag's Etc tab opens a
`UIEnterText` for the title with an optional masked password, then sends `CreateMiniGame`; a click
on a locked game balloon asks for the password (masked) before `VisitMiniGame`. `MiniGameRoomChanged`
opens `UIMiniGame` (titled "Omok - <room title>") and an exit hides it. The board (`OmokBoard`,
code-drawn: owner stones dark, guest stones light, a faint stone under the pointer on the
player's turn) sits left of two seat plates (stone, name, wins, draws and losses, Ready, and a
STEEL outline on the mover), the state line with the 30-second turn timer, a note for the last
refusal or notice, and the seat's actions: Start and Expel for the owner or Ready / Not Ready
for the guest; Draw, Undo, Give Up during a round; Accept and Decline for the opponent's
request; Leave throughout. One command is pending at a time. The mover's client sends
`SkipMiniGameTurn` once when its timer runs out. Results stay over the board until the next
round. Leave, Close and Escape send `LeaveMiniGame` and hide; a new field snapshot drops the room.

Play on the Match Cards set (4080100) opens the same prompt with a "6 pairs | 10 pairs | 15 pairs"
`SegmentedControl` below the password (piece 0-2, default 6 pairs). The same window (titled
"Match Cards - <room title>") shows `MatchCardBoard` in the board slot: the room's cells sized as
4x3, 5x4 or 6x5 code-drawn 3:4 cards, STEEL backs face down, numbers 1-15 face up, matched pairs
muted, and an ORANGE outline on a card the mover may turn. A press sends `FlipMatchCard` for a
face-down card or one of the last unmatched pair (the server turns that pair back on the next
flip). The plates show each seat's matched pairs on a card back; the round's actions are Draw,
Give Up and Leave. The timer restarts on a new mover or a match, not on a first card.

A found `CharacterInfoResult` opens `UICharInfo`, a shell panel titled with the name (Character
Stats' Info header button requests the owner's own). `TypedField` copies the profile
(`player_info::Profile`) and the character's live field look for the preview
(`UICharInfoData.h`). The left card holds the preview, "Lv. N Job", the guild and alliance when
set, and the fame between round − and + buttons (hidden for the owner) that send `GiveFame` like
the menu and disable until `FameResult`, which updates the fame and the status line under the
tabs. Equipment, Pets, Mount, Wish List, Book and Medal tabs show their item slots above their
lines: the visible equipment (a selected slot names its item, "(Cash)" for the cash layer); each
pet's name, level, closeness and fullness; the mount's item, level, EXP and tiredness; wish-list
items resolved through `CashShopCatalog` (a selected slot names it, unknown serials read "Unknown
item"); the book level, card counts and cover (the cover monster's name, else the card's); and the
medal with its completed medal quests. Absent data reads "No pets are out.", "No mount.", "The wish
list is unavailable." and so on. Slots shrink to fit (44 to 28 CSS px) and lines that do not fit
end in "+N more". ABSENT and UNAVAILABLE results print red status lines.

Quests (`UIQuestLog`), World map (`UIWorldMap`), and Party (`UIParty`) use the shell.
Quests has In Progress, Available, and Completed navigation, quest cards (an "[Area]" tag over
the bold title, progress at the right, `SELECTED` fill when chosen), and a 35% detail pane: the
character, a title band, "Starting Lv.", reward tiles (EXP, mesos, and items from `Act.img`; the
last tile counts any that do not fit), the scrolling description, and Forfeit and Track. World map lists the world and its regions
in the navigation (read on the first update), draws the region art on a card with code-drawn
markers, and shows the selected map's name, NPCs, and monsters in a right pane. Party shows
selectable member cards; the leader gets Kick and Make Leader on a selected member, and
`UIParty::show_invite` opens the received-invite dialog. Quest and party packets call
`refresh()` and the `set_*` methods, which only cache data; assets load in `update()`.
Covered by `quest_map_party_panels_test`.

## Entry screens

Character select (`UICharSelect`) is a full-screen `UIElement`, not a shell panel. Its sizes are
units u = `Constants::ui_zoom_for` of the screen, as on the login screen, and
`CharSelectLayout` owns the rectangles: the back control and title at the top left, a 172 u
`HUD_STRONG` info card and the 172 x 34 u Start button 8 u from the right, and one slot per
server-sent slot spread over the width left of the card (slot i of n centres at
`area · (2i + 1) / 2n`). Characters stand at 1.5 times the town's scale on its ground line with
a soft shadow; the selected one has the `Login.img/CharSelect/effect/1` beam and a gold
"Lv. N name" tag. Empty slots show a dashed silhouette that opens character creation. Left and
Right move the selection, and Enter or a double-click starts. Delete... asks for confirmation
before the PIC flow.

The town is a `TownBackdrop` (`IO/Components/TownBackdrop.h`): one of five towns per visit to
character select, never the previous visit's (`Setting<LastTown>`). `new_visit()` runs when the
server list arrives; `visit_town()` returns the visit's town, so a channel switch keeps it.
`TownBackdrop(visit_town())` loads the map's backgrounds, tiles and objects in its first
`update()` and `draw()` fills the screen at 0.6 u per map pixel with the ground at 70 % of the
height, through a draw transform (`set_draw_transform`, `ScreenTransform.h`). `placement()`
returns the transform and the ground's screen y for anything standing on it.

Character creation (`UICharcreation`) is one screen on the same town. `CharCreateLayout` owns its
rectangles: the live preview at 2.25 times the town's scale on the ground line with a soft shadow,
centred left of a 250 u `HUD_STRONG` appearance card pinned 8 u from the right and top, the ♂/♀
toggle, name field and inline error line under the preview, and the 250 x 34 u Create character
button at the bottom right. The card has Random and Reset, skin and hair-colour swatches, and face,
hair, top, bottom, shoes and weapon carousels with String.nx names. `CharCreateOptions` holds `Etc/MakeCharInfo`'s lists per gender,
wraps the carousels, and checks names (4 to 12 letters or digits). Create checks the name with
`NameCharPacket`, then sends `CreateCharPacket` (job 1, Explorer); a taken name, a full roster and a
server refusal (`DELETE_CHAR_RESPONSE` state 9) show inline. Enter creates, Escape goes back, Up and
Down pick a card row and Left and Right change it.

The login and creation screens lay out in `Constants::layout_ui()`, the usable area without the
on-screen keyboard, so an open keyboard moves nothing. While it is open (`Constants::keyboard_open()`:
a browser editor is open and `usable_ui()` ends above `layout_ui()`), a `KeyboardBar`
(`IO/Components/KeyboardBar.h`) docks across the bottom of the area above it: the screen dims under
`BACKDROP` and takes no presses, and the bar holds the focused field (login: Maple ID or password;
creation: the name), the screen's primary button and the inline error above the field. The field's
bounds move into the bar, so the browser editor sits on it. Closing the keyboard restores the screen.

Channel chips call `switch_channel`; the chip shows as pending until the new character list
arrives. The server refuses a channel with `SERVERSTATUS` (opcode 3), which
`ServerStatusHandler` turns into `UICharSelect::channel_rejected()`: the screen re-enables with
"Channel unavailable" under the chips. While a character is selected, `MapPrefetch` walks its
saved map's art over several updates and hands the media chunks to `LazyFS.prefetch`, which
skips chunks already in memory or IndexedDB and downloads one prefetch at a time. The top pill
("Preparing <map> · NN%") shows only while chunks download.

The Settings file persists in the browser's `localStorage` (`kitty.settings`): it loads when
`Configuration` is constructed and saves after every setting change. It holds no passwords or
PIC. Native builds keep the `Settings` file, saved on exit.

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

`-R channel_selector` covers the Channel panel's layout, pending and refusal states, sends, and
refusal texts without assets. `-R trade_window` covers the trade envelopes and their bounds, result
correlation, refusal and notice texts, the invitation prompt, the window's states, sends and layout,
and the Bag pane. `-R buddy_list` covers the social model, the buddy envelopes, the
Buddies panel's order, actions, replies, refreshes and layout, and the chat bar's typed Buddy tab.
`-R guild_board` covers the settings and board envelopes, their bounds and texts, results and the stored board,
the emblem steps, and the Board and Settings tabs by rank with their layout at desktop and phone sizes.
`-R guild_roster` covers the guild section of the model, the rank rules, the guild envelopes, results
and invitation dialog, the Guild panel's states by rank, actions, refreshes and layout, and the chat
bar's typed Guild tab. `-R player_menu` covers the other-character click area, the player menu's entries, layout, fame
states and sends, and the fame texts without assets. `-R char_info` covers the profile copy, the
character info window's card, fame, every tab with and without its data, selection, the preview,
the own-info request and layout at desktop and phone sizes without assets.

`./scripts/run_tests.sh -- -R panel_shell` covers the shell's sizing, close,
tab, and one-panel rules without assets. `-R cursor_router` covers game pointer
routing: one hover sound per button entry, and a press that closes a window
never reaching the HUD beneath it. The Menu, Game Options, and Quick
Slot cases are in the asset suites `hud_menu` and `quickslot_ui`; the Character
and Bag windows are in `character_stats` and `item_inventory`; Skills and Key
Config are in `skill_key_panels`; Shop, Storage, and notices are in
`npc_shop_storage`; NPC dialogue is in `npc_chat` and `npc_dialog`.
Entry screens: `-R entry_screens` (character select and creation layouts, creation options and
names, town placement and rotation, prefetch chunks, Settings round trip), `-R login_flow`
(channel refusal), `-R ui_login_order` (keys and double-clicks), the asset suite
`character_layout` (select, and creation's options, name flow and scrolling card), and
`node tests/lazyfs_prefetch_test.js` for the LazyFS prefetch.

The Bag (`UIItemInventory`, opened by `INVENTORY`, `EQUIPS`, and the HUD Bag
button) draws the equipped slots of its `UIEquipInventory` member on the left,
under an Equipment | Cash | Pet switch, and the inventory grid on the
right over a footer with the used-slot chip, Sort (enabled by Gather's response),
and Gather; equipped-inventory packets reach the member
through `get_equips()`. The Pet layer shows one summoned pet's v83 ability slots (Meso Magnet,
Item Pouch, the HP and MP pouches on the first pet, the Item Ignore Pendant), its name, level, closeness
and fullness, Next while several pets are out and Ignore, which opens `UIPetIgnore`, while the pendant
is worn. A click or tap on a slot opens the item popup
(`ItemCard`, `IO/Components/ItemCard.h`) with Drop and Use, Equip, Unequip, Sit (portable
chairs), Play (Omok and Match Cards sets; both typed only) or Summon and Dismiss (pets);
stacks drop through `UIEnterNumber`. Desktop double-click and drag still work.
`UIStatsinfo` is the Character Stats window (an AP chip in the header; Abilities,
Attack, Defense, and Other category buttons; the selected category's striped table,
with `+` buttons on HP, MP, STR, DEX, INT, and LUK while AP remains; a character card; and, in the
typed build, an Info header button that opens the owner's character info) and
`UISkillbook` the Skills window: locked job tiers show their unlock level, and a
well over a Skill Points box holds the quickslot cells (desktop: three rows of four
in quickslot order with key chips; touch: the HUD's attack outline and skill arc
from `UnifiedHudLayout::compute`, scaled into the well and paged over all 12 cells
by its page dots). Skill cards expand in place with the description and a current
to next level table; on narrow cards the levels share a line and the buttons sit
under it. Its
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
