#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests mark the typed field active, set the owner, swap the UI state and read the prompts.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/MatchCardBoard.h"
#include "client/IO/Components/OmokBoard.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UITypes/UIMiniGame.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/MiniGame.h"
#include "client/Net/MiniRoom.h"
#include "client/Net/PlayerShop.h"
#include "client/Net/TypedField.h"
#undef private

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

// MapMiniRooms draws a hired merchant's employee; no merchant appears in these rooms.
namespace nl::nx
{
    node item;
}

namespace jrc
{
    Animation::Animation(nl::node) {}
    bool Animation::update() { return false; }
    void Animation::draw(const DrawArgument&, float) const {}
}

namespace
{
    // One sent command, with its strings copied before the caller's buffers go away.
    struct Sent
    {
        pb_size_t body = 0;
        kitty_game_v1_MiniGameCommand command{};
        std::string title, password;
        bool has_password = false, has_operation = false;
    };

    std::vector<Sent> commands;
    std::vector<std::pair<Text::Color, std::string>> statuses;
    uint64_t next_sequence = 0;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;
    MapMiniRooms* stage_rooms = nullptr;

    constexpr auto OMOK = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_OMOK;
    constexpr auto MATCH_CARDS = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS;
    constexpr auto TIE = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_TIE;
    constexpr auto UNDO = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNDO;
    constexpr auto NO_PROPOSAL = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNSPECIFIED;
    constexpr auto ACCEPTED = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ACCEPTED;
    constexpr auto REJECTED = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_REJECTED;
    constexpr auto DEAD = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_DEAD;
    constexpr auto NOT_ALLOWED = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_NOT_ALLOWED;
    constexpr auto UNAVAILABLE = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ROOM_UNAVAILABLE;
    constexpr auto WRONG_PASSWORD = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_WRONG_PASSWORD;
    constexpr auto UNSPECIFIED = kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_UNSPECIFIED;

    constexpr pb_size_t CREATE = kitty_game_v1_MiniGameCommand_create_tag;
    constexpr pb_size_t VISIT = kitty_game_v1_MiniGameCommand_visit_tag;
    constexpr pb_size_t LEAVE = kitty_game_v1_MiniGameCommand_leave_tag;
    constexpr pb_size_t EXPEL = kitty_game_v1_MiniGameCommand_expel_tag;
    constexpr pb_size_t READY = kitty_game_v1_MiniGameCommand_set_ready_tag;
    constexpr pb_size_t START = kitty_game_v1_MiniGameCommand_start_tag;
    constexpr pb_size_t PLACE = kitty_game_v1_MiniGameCommand_place_stone_tag;
    constexpr pb_size_t FLIP = kitty_game_v1_MiniGameCommand_flip_card_tag;
    constexpr pb_size_t PROPOSE = kitty_game_v1_MiniGameCommand_propose_tag;
    constexpr pb_size_t ANSWER = kitty_game_v1_MiniGameCommand_answer_tag;
    constexpr pb_size_t FORFEIT = kitty_game_v1_MiniGameCommand_forfeit_tag;
    constexpr pb_size_t SKIP = kitty_game_v1_MiniGameCommand_skip_turn_tag;

    constexpr int32_t OWNER = 7, FRIEND = 8, STRANGER = 9;

    // Keeps the elements it is given so windows and prompts open for real.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

// The seam's real builders, results and room events run against a doubled socket, status line and stage.
namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }

        uint64_t TypedField::send(ClientEnvelope& cmd)
        {
            Sent sent{cmd.which_body, cmd.body.mini_game_command};
            const auto& command = cmd.body.mini_game_command;
            const char* password = command.which_command == CREATE ? command.command.create.password :
                command.which_command == VISIT ? command.command.visit.password : nullptr;
            if (command.which_command == CREATE && command.command.create.title) sent.title = command.command.create.title;
            sent.has_password = password != nullptr;
            if (password) sent.password = password;
            sent.has_operation = cmd.operation_id != nullptr;
            commands.push_back(sent);
            return connected ? ++next_sequence : 0;
        }
    }

    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }
    // MiniRoom asks for a locked player shop's password; these tests visit game rooms only.
    void player_shop::prompt_password(int32_t) {}
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    const std::string& ItemData::get_name() const { return name; }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    MapMiniRooms& Stage::get_minirooms() { return *stage_rooms; }
}

namespace
{
    using Cells = std::vector<uint8_t>;
    typedef PB_BYTES_ARRAY_T(225) WireCells;

    // A room as the server sends it; the wire copy points into this spec's storage.
    struct RoomSpec
    {
        kitty_game_v1_MiniGameKind kind = OMOK;
        std::string title = "Omok room", owner_name = "Player", guest_name = "Friend";
        int32_t owner = OWNER, guest = FRIEND;
        bool locked = true, ready = false;
        int32_t turn = 0;
        kitty_game_v1_MiniGameProposal proposal = NO_PROPOSAL;
        int32_t proposer = 0;
        Cells cells = Cells(mini_game::OMOK_CELLS);
        kitty_game_v1_MiniGameRecord owner_record{2, 1, 0}, guest_record{0, 0, 1};
        uint32_t piece = 3, owner_score = 0, guest_score = 0;

        WireCells bytes{};
        kitty_game_v1_MiniGameRoom wire()
        {
            kitty_game_v1_MiniGameRoom room{};
            room.kind = kind;
            room.title = const_cast<char*>(title.c_str());
            room.password_protected = locked;
            room.piece = piece;
            room.has_owner = true;
            room.owner = {owner, const_cast<char*>(owner_name.c_str()), true, owner_record, owner_score};
            room.has_guest = guest != 0;
            if (guest) room.guest = {guest, const_cast<char*>(guest_name.c_str()), true, guest_record, guest_score};
            room.guest_ready = ready;
            room.turn_id = turn;
            room.proposal = proposal;
            room.proposer_id = proposer;
            bytes.size = static_cast<pb_size_t>(std::min<size_t>(cells.size(), 225));
            std::copy_n(cells.begin(), bytes.size, bytes.bytes);
            room.cells = reinterpret_cast<pb_bytes_array_t*>(&bytes);
            return room;
        }
    };

    TypedField& field() { return TypedField::get(); }
    TestState& ui_state() { return static_cast<TestState&>(*UI::get().state); }

    void show(RoomSpec spec)
    {
        kitty_game_v1_MiniGameRoomChanged change{};
        change.has_room = true;
        change.room = spec.wire();
        field().mini_game_changed(change);
    }

    void ended(RoomSpec spec, kitty_game_v1_MiniGameRoundOutcome outcome, bool forfeit = false)
    {
        kitty_game_v1_MiniGameRoomChanged change{};
        change.has_room = true;
        change.room = spec.wire();
        change.which_change = kitty_game_v1_MiniGameRoomChanged_round_ended_tag;
        change.change.round_ended = {outcome, forfeit};
        field().mini_game_changed(change);
    }

    void declined(RoomSpec spec, kitty_game_v1_MiniGameProposal proposal)
    {
        kitty_game_v1_MiniGameRoomChanged change{};
        change.has_room = true;
        change.room = spec.wire();
        change.which_change = kitty_game_v1_MiniGameRoomChanged_declined_tag;
        change.change.declined = proposal;
        field().mini_game_changed(change);
    }

    void exited(kitty_game_v1_MiniGameExit exit)
    {
        kitty_game_v1_MiniGameRoomChanged change{};
        change.which_change = kitty_game_v1_MiniGameRoomChanged_exited_tag;
        change.change.exited = exit;
        field().mini_game_changed(change);
    }

    RoomSpec guest_view(RoomSpec spec = {})
    {
        field().owner_ = FRIEND;
        return spec;
    }

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {1280, 720, false}, {568, 320, true}, {844, 390, true}};

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }

    bool overlap(const Rectangle<int16_t>& a, const Rectangle<int16_t>& b)
    {
        return a.l() < b.r() && b.l() < a.r() && a.t() < b.b() && b.t() < a.b();
    }

    class ProbeGame : public UIMiniGame
    {
    public:
        static constexpr uint16_t READY_BUTTON = BT_READY, START_BUTTON = BT_START, EXPEL_BUTTON = BT_EXPEL,
            DRAW = BT_DRAW, UNDO_BUTTON = BT_UNDO, GIVE_UP = BT_FORFEIT, ACCEPT = BT_ACCEPT, DECLINE = BT_DECLINE,
            LEAVE_BUTTON = BT_LEAVE;
        using Rows = std::vector<std::vector<uint16_t>>;

        using UIMiniGame::banner_line;
        using UIMiniGame::button_rows;
        using UIMiniGame::cards;
        using UIMiniGame::content;
        using UIMiniGame::note_line;
        using UIMiniGame::note_refused;
        using UIMiniGame::omok;
        using UIMiniGame::pending_request;
        using UIMiniGame::seat_rect;
        using UIMiniGame::seconds_left;
        using UIMiniGame::state_line;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }
        std::string label(uint16_t id) const { return static_cast<const PanelButton&>(*buttons.at(id)).label.get_text(); }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void tap_cell(uint32_t cell) { tap(center(omok().cell_bounds(cell))); }
        void escape() { send_key(0, true, true); }
        void tick(int ms) { for (int t = 0; t < ms; t += Constants::TIMESTEP) update(); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    ProbeGame* window()
    {
        auto element = UI::get().get_element<UIMiniGame>();
        return element ? static_cast<ProbeGame*>(&*element) : nullptr;
    }

    ProbeGame& open_window()
    {
        auto* game = window();
        REQUIRE(game);
        REQUIRE(game->is_active());
        return *game;
    }

    class ProbeText : public UIEnterText
    {
    public:
        using UINotice::frame;
        static constexpr uint16_t OK_BUTTON = OK, CANCEL_BUTTON = CANCEL;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        // The password hint shows while its field is empty and unfocused.
        bool drew_hint()
        {
            secret->release();
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Password (optional)") > 0;
        }
        void press(uint16_t id)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, center(area(id)));
            send_cursor(false, center(area(id)));
        }
    };

    ProbeText* prompt()
    {
        auto* element = ui_state().elements[UIElement::NOTICE].get();
        auto* text = dynamic_cast<UIEnterText*>(element);
        return text && text->is_active() ? static_cast<ProbeText*>(text) : nullptr;
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        MapMiniRooms rooms;

        Fixture()
        {
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            statuses.clear();
            next_sequence = 0;
            connected = true;
            stage_rooms = &rooms;
            field() = TypedField{};
            field().active_ = true;
            field().owner_ = OWNER;
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    Cells stones(std::initializer_list<std::pair<uint32_t, uint8_t>> placed)
    {
        Cells cells(mini_game::OMOK_CELLS);
        for (const auto& [cell, seat] : placed) cells[cell] = seat;
        return cells;
    }
}

TEST_CASE("Omok sets map to their stone sets; other items open nothing")
{
    CHECK_FALSE(mini_game::omok_piece(4079999));
    CHECK(mini_game::omok_piece(4080000) == 0u);
    CHECK(mini_game::omok_piece(4080003) == 3u);
    CHECK(mini_game::omok_piece(4080011) == 11u);
    CHECK_FALSE(mini_game::omok_piece(4080012));
    CHECK_FALSE(mini_game::omok_piece(4080100)); // Match Cards
    CHECK_FALSE(mini_game::omok_piece(0));
    CHECK_FALSE(mini_game::omok_piece(-4080000));
}

TEST_CASE("The room copy keeps every field and owns its strings and cells")
{
    Fixture fixture;
    RoomSpec spec;
    spec.ready = true;
    spec.turn = OWNER;
    spec.proposal = UNDO;
    spec.proposer = FRIEND;
    spec.cells = stones({{112, 1}, {113, 2}});
    auto wire = spec.wire();
    const auto room = mini_game::copy(wire);
    spec.title = "changed";
    spec.bytes.bytes[112] = 0;

    CHECK(room.kind == OMOK);
    CHECK(room.title == "Omok room");
    CHECK(room.locked);
    CHECK(room.piece == 3);
    CHECK(room.owner.id == OWNER);
    CHECK(room.owner.name == "Player");
    CHECK(room.owner.wins == 2);
    CHECK(room.owner.ties == 1);
    CHECK(room.owner.losses == 0);
    REQUIRE(room.guest);
    CHECK(room.guest->name == "Friend");
    CHECK(room.guest->losses == 1);
    CHECK(room.guest_ready);
    CHECK(room.turn == OWNER);
    CHECK(room.proposal == UNDO);
    CHECK(room.proposer == FRIEND);
    REQUIRE(room.cells.size() == mini_game::OMOK_CELLS);
    CHECK(room.cells[112] == 1);
    CHECK(room.cells[113] == 2);

    // No guest, no names and no cells.
    kitty_game_v1_MiniGameRoom bare{};
    bare.kind = OMOK;
    const auto empty = mini_game::copy(bare);
    CHECK_FALSE(empty.guest);
    CHECK(empty.title.empty());
    CHECK(empty.owner.id == 0);
    CHECK(empty.cells.empty());
}

TEST_CASE("Room commands send the F24 envelopes without an operation ID and return their sequence")
{
    Fixture fixture;
    CHECK(mini_game::create(OMOK, "Omok room", "pw", 3) == 1);
    CHECK(mini_game::create(MATCH_CARDS, "Cards", "", 2) == 2);
    CHECK(mini_game::leave() == 3);
    CHECK(mini_game::expel() == 4);
    CHECK(mini_game::set_ready(true) == 5);
    CHECK(mini_game::set_ready(false) == 6);
    CHECK(mini_game::start() == 7);
    CHECK(mini_game::place_stone(112) == 8);
    CHECK(mini_game::propose(TIE) == 9);
    CHECK(mini_game::propose(UNDO) == 10);
    CHECK(mini_game::answer(TIE, true) == 11);
    CHECK(mini_game::answer(UNDO, false) == 12);
    CHECK(mini_game::forfeit() == 13);
    CHECK(mini_game::skip_turn() == 14);
    REQUIRE(commands.size() == 14);
    for (const auto& sent : commands)
    {
        CHECK(sent.body == kitty_game_v1_ClientEnvelope_mini_game_command_tag);
        CHECK_FALSE(sent.has_operation);
    }

    const auto& create = commands[0].command.command.create;
    CHECK(commands[0].command.which_command == CREATE);
    CHECK(create.kind == OMOK);
    CHECK(commands[0].title == "Omok room");
    CHECK(commands[0].password == "pw");
    CHECK(create.piece == 3);
    CHECK(commands[1].command.command.create.kind == MATCH_CARDS);
    CHECK_FALSE(commands[1].has_password); // An empty password opens a public room.
    CHECK(commands[1].command.command.create.piece == 2);

    const std::vector<pb_size_t> tags{CREATE, CREATE, LEAVE, EXPEL, READY, READY, START, PLACE, PROPOSE, PROPOSE, ANSWER,
        ANSWER, FORFEIT, SKIP};
    for (size_t i = 0; i < tags.size(); ++i)
    {
        CAPTURE(i);
        CHECK(commands[i].command.which_command == tags[i]);
        CHECK(field().mini_game_.at(i + 1) == tags[i]);
    }
    CHECK(commands[4].command.command.set_ready.ready);
    CHECK_FALSE(commands[5].command.command.set_ready.ready);
    CHECK(commands[7].command.command.place_stone.cell == 112);
    CHECK(commands[8].command.command.propose.proposal == TIE);
    CHECK(commands[9].command.command.propose.proposal == UNDO);
    CHECK(commands[10].command.command.answer.proposal == TIE);
    CHECK(commands[10].command.command.answer.accepted);
    CHECK(commands[11].command.command.answer.proposal == UNDO);
    CHECK_FALSE(commands[11].command.command.answer.accepted);
}

TEST_CASE("Commands outside the wire bounds, the field or the socket send nothing")
{
    Fixture fixture;
    const std::string title40(mini_game::TITLE_LIMIT, 't'), password20(mini_game::PASSWORD_LIMIT, 'p');
    CHECK(mini_game::create(OMOK, "", "", 0) == 0);
    CHECK(mini_game::create(OMOK, title40 + "t", "", 0) == 0);
    CHECK(mini_game::create(OMOK, "Room", password20 + "p", 0) == 0);
    CHECK(mini_game::create(OMOK, "Room", "", mini_game::OMOK_SETS) == 0);
    CHECK(mini_game::create(MATCH_CARDS, "Room", "", 3) == 0);
    CHECK(mini_game::create(kitty_game_v1_MiniGameKind_MINI_GAME_KIND_UNSPECIFIED, "Room", "", 0) == 0);
    CHECK(mini_game::place_stone(mini_game::OMOK_CELLS) == 0);
    CHECK(mini_game::propose(NO_PROPOSAL) == 0);
    CHECK(mini_game::answer(NO_PROPOSAL, true) == 0);
    CHECK(commands.empty());

    // Bounds: 1- and 40-byte titles, a 20-byte password, the last stone set and cells 0 and 224.
    CHECK(mini_game::create(OMOK, "T", "", 0) != 0);
    CHECK(mini_game::create(OMOK, title40, password20, mini_game::OMOK_SETS - 1) != 0);
    CHECK(mini_game::place_stone(0) != 0);
    CHECK(mini_game::place_stone(mini_game::OMOK_CELLS - 1) != 0);
    CHECK(commands.size() == 4);
    CHECK(commands[1].title == title40);
    CHECK(commands[1].password == password20);

    // An inactive field sends nothing; a refused send records nothing pending.
    field().active_ = false;
    CHECK(mini_game::leave() == 0);
    CHECK(mini_game::start() == 0);
    CHECK(commands.size() == 4);
    field().active_ = true;
    connected = false;
    CHECK(mini_game::forfeit() == 0);
    CHECK(commands.size() == 5);
    CHECK(field().mini_game_.size() == 4);
}

TEST_CASE("Each refusal has its own text; an accepted reply has none")
{
    CHECK(mini_game::refusal_text(PLACE, ACCEPTED).empty());
    CHECK(mini_game::refusal_text(CREATE, DEAD) == "You cannot play while dead.");
    CHECK(mini_game::refusal_text(PLACE, DEAD) == "You cannot play while dead.");
    CHECK(mini_game::refusal_text(CREATE, NOT_ALLOWED) == "You cannot open a game room here.");
    CHECK(mini_game::refusal_text(START, NOT_ALLOWED) == "That is not allowed here.");
    CHECK(mini_game::refusal_text(START, UNAVAILABLE) == "That room is no longer open.");
    CHECK(mini_game::refusal_text(CREATE, WRONG_PASSWORD) == "The password is incorrect.");

    const std::vector<std::pair<pb_size_t, std::string>> rejected{
        {CREATE, "You cannot open a game room now."}, {LEAVE, "You cannot leave the room now."},
        {EXPEL, "There is no opponent to expel."}, {READY, "You cannot change ready now."},
        {START, "Your opponent is not ready yet."}, {PLACE, "You cannot place a stone there."},
        {PROPOSE, "You cannot ask for that now."}, {ANSWER, "That request is no longer open."},
        {FORFEIT, "You cannot give up now."}, {SKIP, "The turn could not be passed."},
        {FLIP, "You cannot turn that card over."}, {0, "You cannot do that right now."}};
    for (const auto& [tag, text] : rejected)
    {
        CAPTURE(tag);
        CHECK(mini_game::refusal_text(tag, REJECTED) == text);
        // An unknown status reads as the command's refusal.
        CHECK(mini_game::refusal_text(tag, UNSPECIFIED) == text);
    }
}

TEST_CASE("Results settle their command once: refusals are red status lines and reach the window")
{
    Fixture fixture;
    show({});
    auto& game = open_window();

    const auto start = mini_game::start();
    game.sent(start);
    CHECK(game.pending_request() == start);
    field().mini_game_result(start + 1, REJECTED);
    CHECK(statuses.empty());
    CHECK(game.pending_request() == start);

    field().mini_game_result(start, REJECTED);
    REQUIRE(statuses.size() == 1);
    CHECK(statuses[0] == std::make_pair(Text::RED, std::string("Your opponent is not ready yet.")));
    CHECK(game.pending_request() == 0);
    CHECK(game.note_line() == "Your opponent is not ready yet.");
    CHECK(game.note_refused());
    CHECK(field().mini_game_.empty());
    field().mini_game_result(start, REJECTED); // Repeated.
    CHECK(statuses.size() == 1);

    // Accepted: no status line, and the note clears.
    const auto expel = mini_game::expel();
    game.sent(expel);
    field().mini_game_result(expel, ACCEPTED);
    CHECK(statuses.size() == 1);
    CHECK(game.note_line().empty());
    CHECK_FALSE(game.note_refused());

    // A create refusal arrives with no window.
    ui_state().elements[UIElement::MINIGAME].reset();
    const auto create = mini_game::create(OMOK, "Room", "", 0);
    field().mini_game_result(create, NOT_ALLOWED);
    REQUIRE(statuses.size() == 2);
    CHECK(statuses[1] == std::make_pair(Text::RED, std::string("You cannot open a game room here.")));

    // A visit's result belongs to the balloon seam, not to the room commands.
    REQUIRE(field().visit_mini_game(STRANGER));
    field().mini_game_result(field().visit_, WRONG_PASSWORD);
    CHECK(statuses.size() == 2);
}

TEST_CASE("Room state opens the window once, follows every change and closes it on exit")
{
    Fixture fixture;
    CHECK_FALSE(mini_game::room());
    const auto before = mini_game::revision();
    RoomSpec spec;
    spec.guest = 0;
    show(spec);
    REQUIRE(mini_game::room());
    CHECK(mini_game::revision() > before);
    auto& game = open_window();
    CHECK(game.get_type() == UIElement::MINIGAME);
    CHECK(game.state_line() == "Waiting for an opponent to join.");
    CHECK(game.drew("Omok - Omok room"));
    CHECK(game.drew("Open seat"));
    CHECK(statuses.empty());

    // A guest joins: the same window updates on its next frame.
    spec.guest = FRIEND;
    show(spec);
    CHECK(window() == &game);
    game.update();
    CHECK(game.state_line() == "Waiting for Friend to get ready.");
    CHECK(game.drew("Friend"));
    CHECK(game.drew("Wins 0  Draws 0  Losses 1"));
    CHECK(game.drew("Wins 2  Draws 1  Losses 0"));

    const std::vector<std::tuple<kitty_game_v1_MiniGameExit, std::string, Text::Color>> exits{
        {kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_LEFT, "You left the game room.", Text::WHITE},
        {kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_CLOSED, "The game room was closed.", Text::WHITE},
        {kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_EXPELLED, "You were expelled from the game room.", Text::RED}};
    for (const auto& [exit, text, color] : exits)
    {
        CAPTURE(text);
        statuses.clear();
        show(spec);
        REQUIRE(open_window().is_active());
        mini_game::start();
        exited(exit);
        CHECK_FALSE(mini_game::room());
        CHECK_FALSE(window()->is_active());
        CHECK(field().mini_game_.empty());
        REQUIRE(statuses.size() == 1);
        CHECK(statuses[0] == std::make_pair(color, text));
    }

    // An exit without a window still clears the room; the next room opens a new window.
    ui_state().elements[UIElement::MINIGAME].reset();
    exited(kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_CLOSED);
    CHECK_FALSE(mini_game::room());
    show(spec);
    CHECK(open_window().state_line() == "Waiting for Friend to get ready.");
}

TEST_CASE("A new field snapshot drops the room and hides the window without a status line")
{
    Fixture fixture;
    show({});
    REQUIRE(open_window().is_active());
    mini_game::forfeit();
    const auto before = mini_game::revision();
    field().mini_game_drop();
    CHECK_FALSE(mini_game::room());
    CHECK(mini_game::revision() > before);
    CHECK(field().mini_game_.empty());
    CHECK_FALSE(window()->is_active());
    CHECK(statuses.empty());

    // Without a window it only forgets the room.
    ui_state().elements[UIElement::MINIGAME].reset();
    show({});
    ui_state().elements[UIElement::MINIGAME].reset();
    field().mini_game_drop();
    CHECK_FALSE(mini_game::room());
}

TEST_CASE("The owner waits for a guest, then for Ready, then starts or expels")
{
    Fixture fixture;
    RoomSpec spec;
    spec.guest = 0;
    show(spec);
    auto& game = open_window();
    using Rows = ProbeGame::Rows;
    CHECK(game.button_rows() == Rows{{ProbeGame::START_BUTTON, ProbeGame::EXPEL_BUTTON}, {ProbeGame::LEAVE_BUTTON}});
    CHECK_FALSE(game.enabled(ProbeGame::START_BUTTON));
    CHECK_FALSE(game.enabled(ProbeGame::EXPEL_BUTTON));
    CHECK(game.enabled(ProbeGame::LEAVE_BUTTON));
    for (const auto id : {ProbeGame::READY_BUTTON, ProbeGame::DRAW, ProbeGame::GIVE_UP, ProbeGame::ACCEPT})
        CHECK_FALSE(game.shown(id));
    game.press(ProbeGame::START_BUTTON);
    game.press(ProbeGame::EXPEL_BUTTON);
    CHECK(commands.empty());

    spec.guest = FRIEND;
    show(spec);
    game.update();
    CHECK_FALSE(game.enabled(ProbeGame::START_BUTTON));
    CHECK(game.enabled(ProbeGame::EXPEL_BUTTON));
    CHECK_FALSE(game.drew("Ready"));

    spec.ready = true;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Friend is ready. Press Start.");
    CHECK(game.enabled(ProbeGame::START_BUTTON));
    CHECK(game.drew("Ready"));
    game.press(ProbeGame::START_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == START);
    CHECK(game.pending_request() == 1);
    // While it is pending the actions wait, except Leave.
    CHECK_FALSE(game.enabled(ProbeGame::START_BUTTON));
    CHECK_FALSE(game.enabled(ProbeGame::EXPEL_BUTTON));
    CHECK(game.enabled(ProbeGame::LEAVE_BUTTON));
    game.press(ProbeGame::EXPEL_BUTTON);
    CHECK(commands.size() == 1);
    field().mini_game_result(1, ACCEPTED);
    game.press(ProbeGame::EXPEL_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1].command.which_command == EXPEL);
}

TEST_CASE("The guest toggles Ready and waits for the owner")
{
    Fixture fixture;
    auto spec = guest_view();
    show(spec);
    auto& game = open_window();
    CHECK(game.button_rows() == ProbeGame::Rows{{ProbeGame::READY_BUTTON}, {ProbeGame::LEAVE_BUTTON}});
    CHECK(game.state_line() == "Press Ready when you are set.");
    CHECK(game.label(ProbeGame::READY_BUTTON) == "Ready");
    CHECK_FALSE(game.shown(ProbeGame::START_BUTTON));
    CHECK_FALSE(game.shown(ProbeGame::EXPEL_BUTTON));
    game.press(ProbeGame::READY_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == READY);
    CHECK(commands[0].command.command.set_ready.ready);
    field().mini_game_result(1, ACCEPTED);

    spec.ready = true;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Waiting for Player to start.");
    CHECK(game.label(ProbeGame::READY_BUTTON) == "Not Ready");
    game.press(ProbeGame::READY_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK_FALSE(commands[1].command.command.set_ready.ready);

    // A refused toggle is the window's red note.
    field().mini_game_result(2, REJECTED);
    CHECK(game.note_line() == "You cannot change ready now.");
    CHECK(game.note_refused());
}

TEST_CASE("During a round the mover places stones on empty cells, once per press")
{
    Fixture fixture;
    RoomSpec spec;
    spec.turn = OWNER;
    spec.cells = stones({{0, 2}});
    show(spec);
    auto& game = open_window();
    CHECK(game.state_line() == "Your turn - 30s");
    CHECK(game.button_rows() == ProbeGame::Rows{{ProbeGame::DRAW, ProbeGame::UNDO_BUTTON},
        {ProbeGame::GIVE_UP, ProbeGame::LEAVE_BUTTON}});
    CHECK(game.enabled(ProbeGame::DRAW));
    CHECK_FALSE(game.enabled(ProbeGame::UNDO_BUTTON)); // No own stone to take back.

    // An occupied cell and a tap outside the board send nothing.
    game.tap_cell(0);
    game.tap({static_cast<int16_t>(game.omok().bounds().r() + 2), center(game.omok().bounds()).y()});
    CHECK(commands.empty());

    // Row-major: x 7, y 7 is cell 112. A held press sends once.
    game.tap_cell(112);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == PLACE);
    CHECK(commands[0].command.command.place_stone.cell == 112);
    game.send_cursor(true, center(game.omok().cell_bounds(113)));
    CHECK(commands.size() == 1); // Pending.
    field().mini_game_result(1, REJECTED);
    CHECK(game.note_line() == "You cannot place a stone there.");
    ++test_support::cursor_press_id;
    game.send_cursor(true, center(game.omok().cell_bounds(113)));
    game.send_cursor(true, center(game.omok().cell_bounds(113)));
    REQUIRE(commands.size() == 2);
    CHECK(commands[1].command.command.place_stone.cell == 113);
    field().mini_game_result(2, ACCEPTED);

    // The opponent's turn: nothing is placed.
    spec.turn = FRIEND;
    spec.cells = stones({{0, 2}, {113, 1}});
    show(spec);
    game.update();
    CHECK(game.state_line() == "Friend's turn - 30s");
    CHECK(game.enabled(ProbeGame::UNDO_BUTTON));
    game.tap_cell(114);
    CHECK(commands.size() == 2);
}

TEST_CASE("The board maps cells row-major and draws each stone")
{
    OmokBoard board;
    board.set_area({0, 300, 0, 160});
    CHECK(board.bounds() == Rectangle<int16_t>(75, 225, 5, 155)); // 10 px cells, centred.
    CHECK(board.cell_bounds(0) == Rectangle<int16_t>(75, 85, 5, 15));
    CHECK(board.cell_bounds(224) == Rectangle<int16_t>(215, 225, 145, 155));
    CHECK(board.cell_bounds(225).empty());
    CHECK(board.cell_at({75, 5}) == 0u);
    CHECK(board.cell_at({224, 154}) == 224u);
    CHECK(board.cell_at({75 + 3 * 10 + 5, 5 + 7 * 10 + 5}) == 108u);
    CHECK_FALSE(board.cell_at({74, 50}));
    CHECK(board.cell_at({225, 50}) == 74u); // Edges are inclusive, as Rectangle::contains.
    CHECK_FALSE(board.cell_at({226, 50}));
    CHECK_FALSE(board.cell_at({100, 156}));

    test_support::HudFixture hud;
    board.draw(stones({}));
    const auto empty = test_support::rgba_draws.size();
    test_support::rgba_draws.clear();
    board.draw(stones({{0, 1}, {1, 2}, {2, 9}}));
    // An owner stone is one circle, a guest stone a circle and ring; an unknown value draws nothing.
    CHECK(test_support::rgba_draws.size() == empty + 3);
    test_support::rgba_draws.clear();
    board.draw(stones({}), 5u, OmokBoard::OWNER);
    CHECK(test_support::rgba_draws.size() == empty + 1);
    test_support::rgba_draws.clear();
    board.draw(stones({{5, 2}}), 5u, OmokBoard::OWNER); // No preview over a stone.
    CHECK(test_support::rgba_draws.size() == empty + 2);

    OmokBoard tiny;
    tiny.set_area({0, 14, 0, 14});
    CHECK(tiny.bounds().empty());
    CHECK_FALSE(tiny.cell_at({1, 1}));
}

TEST_CASE("The mover's timer passes the turn once after 30 seconds; a new turn restarts it")
{
    Fixture fixture;
    RoomSpec spec;
    spec.turn = OWNER;
    show(spec);
    auto& game = open_window();
    CHECK(game.seconds_left() == 30);
    game.tick(1000);
    CHECK(game.seconds_left() == 29);
    CHECK(game.state_line() == "Your turn - 29s");
    game.tick(28000);
    CHECK(commands.empty());
    game.tick(1000);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == SKIP);
    CHECK(game.seconds_left() == 0);
    game.tick(5000);
    CHECK(commands.size() == 1);
    field().mini_game_result(1, ACCEPTED);
    game.tick(1000);
    CHECK(commands.size() == 1);

    // The opponent's turn restarts the count and is never passed by this client.
    spec.turn = FRIEND;
    show(spec);
    game.update();
    CHECK(game.seconds_left() == 30);
    game.tick(40000);
    CHECK(commands.size() == 1);
    CHECK(game.state_line() == "Friend's turn - 0s");

    // A declined request keeps the mover and the board, so the count goes on.
    spec.turn = OWNER;
    show(spec);
    game.tick(10000);
    declined(spec, TIE);
    game.update();
    CHECK(game.seconds_left() == 20);
    // A stone changes the board and restarts it.
    spec.cells = stones({{1, 2}, {2, 1}});
    show(spec);
    game.update();
    CHECK(game.seconds_left() == 30);

    // Outside a round nothing counts.
    spec.turn = 0;
    show(spec);
    game.tick(40000);
    CHECK(commands.size() == 1);
}

TEST_CASE("Requests: Draw and Undo ask, the opponent answers in the window, a decline is a notice")
{
    Fixture fixture;
    RoomSpec spec;
    spec.turn = OWNER;
    spec.cells = stones({{112, 1}});
    show(spec);
    auto& game = open_window();
    game.press(ProbeGame::DRAW);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == PROPOSE);
    CHECK(commands[0].command.command.propose.proposal == TIE);
    field().mini_game_result(1, ACCEPTED);
    game.press(ProbeGame::UNDO_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1].command.command.propose.proposal == UNDO);
    field().mini_game_result(2, REJECTED);
    CHECK(game.note_line() == "You cannot ask for that now.");

    // The player's own request waits: both requests are disabled.
    spec.proposal = TIE;
    spec.proposer = OWNER;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Asked Friend for a draw.");
    CHECK_FALSE(game.enabled(ProbeGame::DRAW));
    CHECK_FALSE(game.enabled(ProbeGame::UNDO_BUTTON));
    CHECK(game.enabled(ProbeGame::GIVE_UP));
    spec.proposal = UNDO;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Asked Friend to take back a move.");

    // The opponent's request: Accept and Decline answer it.
    spec.proposer = FRIEND;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Friend asks to take back a move.");
    CHECK(game.button_rows() == ProbeGame::Rows{{ProbeGame::ACCEPT, ProbeGame::DECLINE}, {ProbeGame::LEAVE_BUTTON}});
    game.press(ProbeGame::ACCEPT);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2].command.which_command == ANSWER);
    CHECK(commands[2].command.command.answer.proposal == UNDO);
    CHECK(commands[2].command.command.answer.accepted);
    field().mini_game_result(3, REJECTED);
    CHECK(game.note_line() == "That request is no longer open.");
    spec.proposal = TIE;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Friend asks for a draw.");
    game.press(ProbeGame::DECLINE);
    REQUIRE(commands.size() == 4);
    CHECK(commands[3].command.command.answer.proposal == TIE);
    CHECK_FALSE(commands[3].command.command.answer.accepted);
    field().mini_game_result(4, ACCEPTED);

    // The decline reaches both players as a notice and a status line.
    spec.proposal = NO_PROPOSAL;
    spec.proposer = 0;
    declined(spec, TIE);
    CHECK(game.note_line() == "The draw request was declined.");
    CHECK_FALSE(game.note_refused());
    REQUIRE_FALSE(statuses.empty());
    CHECK(statuses.back() == std::make_pair(Text::WHITE, std::string("The draw request was declined.")));
    declined(spec, UNDO);
    CHECK(game.note_line() == "The take-back request was declined.");
}

TEST_CASE("Round results read from the player's seat and stay over the board until the next round")
{
    Fixture fixture;
    RoomSpec spec;
    show(spec);
    auto& game = open_window();
    using Outcome = kitty_game_v1_MiniGameRoundOutcome;
    const auto OWNER_WON = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_OWNER_WON;
    const auto GUEST_WON = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_GUEST_WON;
    const auto DRAW_OUTCOME = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_DRAW;
    const std::vector<std::tuple<int32_t, Outcome, bool, std::string>> cases{
        {OWNER, OWNER_WON, false, "You win!"}, {OWNER, GUEST_WON, false, "You lose."},
        {FRIEND, GUEST_WON, false, "You win!"}, {FRIEND, OWNER_WON, false, "You lose."},
        {OWNER, OWNER_WON, true, "Friend gave up. You win!"}, {OWNER, GUEST_WON, true, "You gave up."},
        {FRIEND, GUEST_WON, true, "Player gave up. You win!"}, {FRIEND, OWNER_WON, true, "You gave up."},
        {OWNER, DRAW_OUTCOME, false, "The game is a draw."},
        {FRIEND, kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_UNSPECIFIED, false, "The game is over."}};
    for (const auto& [self, outcome, forfeit, text] : cases)
    {
        CAPTURE(text);
        field().owner_ = self;
        statuses.clear();
        ended(spec, outcome, forfeit);
        CHECK(game.banner_line() == text);
        CHECK(game.drew(text));
        REQUIRE(statuses.size() == 1);
        CHECK(statuses[0] == std::make_pair(Text::WHITE, text));
    }

    // A nameless opponent.
    field().owner_ = OWNER;
    spec.guest_name.clear();
    ended(spec, OWNER_WON, true);
    CHECK(game.banner_line() == "Your opponent gave up. You win!");

    // Ready again keeps it; the next round clears it.
    spec.ready = true;
    show(spec);
    game.update();
    CHECK_FALSE(game.banner_line().empty());
    spec.turn = OWNER;
    show(spec);
    game.update();
    CHECK(game.banner_line().empty());
    CHECK_FALSE(game.drew("Your opponent gave up. You win!"));

    // A new opponent clears it too.
    spec.turn = 0;
    ended(spec, OWNER_WON);
    spec.guest = STRANGER;
    show(spec);
    game.update();
    CHECK(game.banner_line().empty());
}

TEST_CASE("Give Up forfeits; Leave, Close and Escape leave the room and hide the window")
{
    Fixture fixture;
    RoomSpec spec;
    spec.turn = FRIEND;
    show(spec);
    auto& game = open_window();
    game.press(ProbeGame::GIVE_UP);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == FORFEIT);
    field().mini_game_result(1, REJECTED);
    CHECK(game.note_line() == "You cannot give up now.");

    game.press(ProbeGame::LEAVE_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1].command.which_command == LEAVE);
    CHECK_FALSE(game.is_active());

    show(spec);
    auto& again = open_window();
    again.escape();
    REQUIRE(commands.size() == 3);
    CHECK(commands[2].command.which_command == LEAVE);
    CHECK_FALSE(again.is_active());

    // An unsent leave is a red status line; the window still hides.
    show(spec);
    connected = false;
    open_window().escape();
    CHECK_FALSE(window()->is_active());
    REQUIRE_FALSE(statuses.empty());
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("You cannot leave the room now.")));

    // Hiding after the room is gone sends nothing.
    connected = true;
    exited(kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_CLOSED);
    const auto sent = commands.size();
    window()->escape();
    CHECK(commands.size() == sent);
}

TEST_CASE("An unsent command is the window's red note and leaves nothing pending")
{
    Fixture fixture;
    RoomSpec spec;
    spec.ready = true;
    show(spec);
    auto& game = open_window();
    field().active_ = false;
    game.press(ProbeGame::START_BUTTON);
    CHECK(game.note_line() == "The game command could not be sent.");
    CHECK(game.note_refused());
    CHECK(game.pending_request() == 0);
    CHECK(game.enabled(ProbeGame::START_BUTTON));
}

TEST_CASE("Creating a room asks for a title and an optional password, then sends CreateMiniGame")
{
    Fixture fixture;
    mini_game::prompt_create(5);
    auto* dialog = prompt();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Name your room. A password keeps it private.");
    CHECK(dialog->entry.get_limit() == mini_game::TITLE_LIMIT);
    CHECK(dialog->entry.get_state() == Textfield::FOCUSED);
    CHECK(dialog->entry.crypt == 0);
    REQUIRE(dialog->secret);
    CHECK(dialog->secret->input.get_limit() == mini_game::PASSWORD_LIMIT);
    CHECK(dialog->secret->input.get_browser_input() == Textfield::BrowserInput::Password);
    CHECK(dialog->secret->input.crypt == '*');
    CHECK(dialog->secret->hint.get_text() == "Password (optional)");

    // The title is required; Return and Open do nothing without it.
    dialog->secret->set_text("pw");
    dialog->send_key(KeyAction::RETURN, true, false);
    dialog->press(ProbeText::OK_BUTTON);
    CHECK(commands.empty());
    REQUIRE(prompt());

    dialog->entry.change_text("  Omok room ");
    dialog->press(ProbeText::OK_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == CREATE);
    CHECK(commands[0].command.command.create.kind == OMOK);
    CHECK(commands[0].title == "Omok room");
    CHECK(commands[0].password == "pw");
    CHECK(commands[0].command.command.create.piece == 5);
    CHECK_FALSE(prompt());

    // No password opens a public room; Return submits.
    mini_game::prompt_create(0);
    prompt()->entry.change_text("Open");
    prompt()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 2);
    CHECK_FALSE(commands[1].has_password);

    // A blank title sends nothing and says so; Cancel and Escape send nothing.
    mini_game::prompt_create(0);
    prompt()->entry.change_text("   ");
    prompt()->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.size() == 2);
    REQUIRE_FALSE(statuses.empty());
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("The room could not be opened.")));
    mini_game::prompt_create(0);
    prompt()->entry.change_text("Room");
    prompt()->press(ProbeText::CANCEL_BUTTON);
    CHECK_FALSE(prompt());
    mini_game::prompt_create(0);
    prompt()->entry.change_text("Room");
    prompt()->send_key(0, true, true);
    CHECK_FALSE(prompt());
    CHECK(commands.size() == 2);
}

TEST_CASE("The text prompt's password field sits below the title, takes presses in its whole box and fits")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        mini_game::prompt_create(0);
        auto* dialog = prompt();
        REQUIRE(dialog);
        REQUIRE(dialog->secret);
        const auto title = dialog->box, password = dialog->secret->box;
        CHECK(inside(dialog->frame().body, title));
        CHECK(inside(dialog->frame().body, password));
        CHECK(password.t() > title.b());
        CHECK(password.height() == title.height());
        CHECK(title.height() >= Constants::ui_pixels(view.touch ? 44 : 36));
        CHECK_FALSE(overlap(password, dialog->area(ProbeText::OK_BUTTON)));
        ++test_support::cursor_press_id;
        dialog->send_cursor(true, {static_cast<int16_t>(password.r() - 2), center(password).y()});
        CHECK(dialog->secret->focused());
        CHECK(dialog->drew_hint());
    }

    // The one-field form keeps its single row and no password field.
    Fixture fixture;
    UI::get().emplace<UIEnterText>("Title", "Question", [](const std::string&) {}, 10);
    REQUIRE(prompt());
    CHECK_FALSE(prompt()->secret);
    CHECK(prompt()->box.height() == Constants::ui_pixels(36));
    CHECK(prompt()->entry.crypt == 0);
    CHECK(prompt()->entry.get_browser_input() == Textfield::BrowserInput::Text);
}

TEST_CASE("A locked balloon asks for its password and visits with it; an open one visits directly")
{
    Fixture fixture;
    REQUIRE(mini_room::visit({MapMiniRooms::OMOK, STRANGER, true}));
    CHECK(commands.empty());
    auto* dialog = prompt();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "This room is locked. Enter its password to join.");
    CHECK_FALSE(dialog->secret);
    CHECK(dialog->entry.get_limit() == mini_game::PASSWORD_LIMIT);
    CHECK(dialog->entry.get_browser_input() == Textfield::BrowserInput::Password);
    CHECK(dialog->entry.crypt == '*');
    dialog->press(ProbeText::OK_BUTTON); // Empty: nothing.
    CHECK(commands.empty());
    dialog->entry.change_text("secret");
    dialog->press(ProbeText::OK_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == VISIT);
    CHECK(commands[0].command.command.visit.owner_id == STRANGER);
    CHECK(commands[0].password == "secret");
    CHECK(field().visit_ == 1);

    // While that visit is pending another locked balloon asks nothing.
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, OWNER, true}));
    CHECK_FALSE(prompt());

    // A wrong password is the balloon seam's red status line.
    field().visit_result(1, mini_room::refusal_text(WRONG_PASSWORD));
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("The password is incorrect.")));

    // A password answered after a visit started elsewhere is not sent and says so.
    REQUIRE(mini_room::visit({MapMiniRooms::MATCH_CARDS, STRANGER, true}));
    REQUIRE(mini_room::visit({MapMiniRooms::OMOK, FRIEND}));
    REQUIRE(commands.size() == 2);
    CHECK_FALSE(commands[1].has_password);
    prompt()->entry.change_text("late");
    prompt()->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.size() == 2);
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string(mini_room::REFUSED)));

    // Passwords over 20 bytes are never sent.
    field().visit_ = 0;
    CHECK_FALSE(field().visit_mini_game(STRANGER, std::string(mini_game::PASSWORD_LIMIT + 1, 'p')));
    CHECK(field().visit_mini_game(STRANGER, std::string(mini_game::PASSWORD_LIMIT, 'p')));
    CHECK(commands.back().password.size() == mini_game::PASSWORD_LIMIT);

    // An inactive field asks nothing.
    field().visit_ = 0;
    field().active_ = false;
    ui_state().elements[UIElement::NOTICE].reset();
    CHECK_FALSE(mini_room::visit({MapMiniRooms::OMOK, STRANGER, true}));
    CHECK_FALSE(prompt());
}

TEST_CASE("Board, plates, lines and buttons fit the content without overlapping at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        const int16_t target = Constants::ui_pixels(44);
        RoomSpec spec;
        spec.turn = OWNER;
        spec.cells = stones({{112, 1}});
        show(spec);
        auto& game = open_window();
        const auto content = game.content();
        const auto board = game.omok().bounds();
        CHECK(inside(content, board));
        CHECK(board.width() == board.height());
        CHECK(board.width() >= OmokBoard::SIZE * 14);
        CHECK(game.omok().cell_bounds(0).width() >= 14);
        const std::vector<Rectangle<int16_t>> side{game.seat_rect(false), game.seat_rect(true)};
        for (const auto& rect : side)
        {
            CHECK(inside(content, rect));
            CHECK_FALSE(overlap(board, rect));
        }
        CHECK(side[1].t() > side[0].b());
        std::vector<Rectangle<int16_t>> placed;
        for (const auto& row : game.button_rows())
            for (const auto id : row)
            {
                CAPTURE(id);
                const auto rect = game.area(id);
                CHECK(inside(content, rect));
                CHECK(rect.height() >= target);
                CHECK(rect.width() >= target);
                CHECK(rect.t() > side[1].b());
                CHECK_FALSE(overlap(board, rect));
                for (const auto& other : placed) CHECK_FALSE(overlap(other, rect));
                placed.push_back(rect);
            }
        CHECK(game.drew("Your turn - 30s"));
    }
}

namespace
{
    // A Match Cards room of 6 pairs, all face down, the owner to move.
    RoomSpec card_room(size_t slots = 12)
    {
        RoomSpec spec;
        spec.kind = MATCH_CARDS;
        spec.title = "Cards";
        spec.locked = false;
        spec.piece = 0;
        spec.turn = OWNER;
        spec.cells = Cells(slots);
        return spec;
    }

    Cells faces(size_t slots, std::initializer_list<std::pair<uint32_t, uint8_t>> shown)
    {
        Cells cells(slots);
        for (const auto& [slot, face] : shown) cells[slot] = face;
        return cells;
    }

    void tap_card(ProbeGame& game, uint32_t slot) { game.tap(center(game.cards().card_bounds(slot))); }
}

TEST_CASE("The Bag plays Omok sets and the Match Cards set; other items play nothing")
{
    Fixture fixture;
    CHECK(mini_game::playable(4080000));
    CHECK(mini_game::playable(4080011));
    CHECK(mini_game::playable(mini_game::MATCH_CARDS_SET));
    CHECK_FALSE(mini_game::playable(4080012));
    CHECK_FALSE(mini_game::playable(4080099));
    CHECK_FALSE(mini_game::playable(4080101));
    CHECK_FALSE(mini_game::playable(0));

    mini_game::play(mini_game::MATCH_CARDS_SET);
    REQUIRE(prompt());
    CHECK(prompt()->title.get_text() == "Match Cards");
    CHECK(prompt()->choice);
    prompt()->send_key(0, true, true);

    mini_game::play(4080004);
    REQUIRE(prompt());
    CHECK(prompt()->title.get_text() == "Omok");
    CHECK_FALSE(prompt()->choice); // Omok has no deck size.
    prompt()->send_key(0, true, true);

    mini_game::play(4080101);
    mini_game::play(0);
    CHECK_FALSE(prompt());
    CHECK(commands.empty());
}

TEST_CASE("The Match Cards prompt asks for a title, an optional password and the deck size")
{
    Fixture fixture;
    mini_game::prompt_match_cards();
    auto* dialog = prompt();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Name your room and pick the deck. A password keeps it private.");
    CHECK(dialog->entry.get_limit() == mini_game::TITLE_LIMIT);
    REQUIRE(dialog->secret);
    CHECK(dialog->secret->input.get_limit() == mini_game::PASSWORD_LIMIT);
    REQUIRE(dialog->choice);
    CHECK(dialog->choice->selected() == 0);
    test_support::drawn_text.clear();
    dialog->draw(1.0f);
    for (const auto* label : {"6 pairs", "10 pairs", "15 pairs"})
        CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), label) == 1);

    // The title is still required.
    dialog->press(ProbeText::OK_BUTTON);
    CHECK(commands.empty());

    // The default deck is 6 pairs (piece 0).
    dialog->entry.change_text(" Cards ");
    dialog->press(ProbeText::OK_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == CREATE);
    CHECK(commands[0].command.command.create.kind == MATCH_CARDS);
    CHECK(commands[0].title == "Cards");
    CHECK_FALSE(commands[0].has_password);
    CHECK(commands[0].command.command.create.piece == 0);

    // A press on a segment picks it; the last press wins.
    for (const auto& [segment, piece] : std::vector<std::pair<size_t, uint32_t>>{{2, 2}, {1, 1}})
    {
        CAPTURE(segment);
        mini_game::prompt_match_cards();
        dialog = prompt();
        REQUIRE(dialog);
        for (const size_t pick : {size_t{0}, segment})
        {
            ++test_support::cursor_press_id;
            dialog->send_cursor(true, center(dialog->choice->segment_bounds(pick)));
            dialog->send_cursor(false, center(dialog->choice->segment_bounds(pick)));
        }
        CHECK(dialog->choice->selected() == segment);
        dialog->entry.change_text("Deck");
        dialog->secret->set_text("pw");
        dialog->send_key(KeyAction::RETURN, true, false);
        REQUIRE(commands.size() == (piece == 2 ? 2u : 3u));
        CHECK(commands.back().command.command.create.piece == piece);
        CHECK(commands.back().password == "pw");
    }

    // Hovering a segment changes nothing.
    mini_game::prompt_match_cards();
    dialog = prompt();
    dialog->send_cursor(false, center(dialog->choice->segment_bounds(2)));
    CHECK(dialog->choice->selected() == 0);

    // Cancel and Escape send nothing.
    dialog->entry.change_text("Deck");
    dialog->press(ProbeText::CANCEL_BUTTON);
    CHECK_FALSE(prompt());
    mini_game::prompt_match_cards();
    prompt()->entry.change_text("Deck");
    prompt()->send_key(0, true, true);
    CHECK_FALSE(prompt());
    CHECK(commands.size() == 3);

    // An unsent create is a red status line.
    connected = false;
    mini_game::prompt_match_cards();
    prompt()->entry.change_text("Deck");
    prompt()->send_key(KeyAction::RETURN, true, false);
    REQUIRE_FALSE(statuses.empty());
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("The room could not be opened.")));
}

TEST_CASE("The deck row sits below the password, inside the dialog, at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        mini_game::prompt_match_cards();
        auto* dialog = prompt();
        REQUIRE(dialog);
        REQUIRE(dialog->choice);
        const auto body = dialog->frame().body, password = dialog->secret->box;
        const auto first = dialog->choice->segment_bounds(0), last = dialog->choice->segment_bounds(2);
        const Rectangle<int16_t> row(first.l(), last.r(), first.t(), first.b());
        CHECK(inside(body, row));
        CHECK(row.t() > password.b());
        CHECK(row.height() == password.height());
        CHECK(row.height() >= Constants::ui_pixels(view.touch ? 44 : 36));
        CHECK(inside(Rectangle<int16_t>(0, Constants::viewwidth(), 0, Constants::viewheight()), body));
        CHECK_FALSE(overlap(row, dialog->area(ProbeText::OK_BUTTON)));
        CHECK_FALSE(overlap(row, dialog->area(ProbeText::CANCEL_BUTTON)));
        for (size_t i = 0; i < 2; ++i)
            CHECK(dialog->choice->segment_bounds(i).r() <= dialog->choice->segment_bounds(i + 1).l());
    }
}

TEST_CASE("FlipMatchCard sends its slot below 30 without an operation ID")
{
    Fixture fixture;
    CHECK(mini_game::flip_card(0) == 1);
    CHECK(mini_game::flip_card(mini_game::MATCH_CARD_SLOTS - 1) == 2);
    CHECK(mini_game::flip_card(mini_game::MATCH_CARD_SLOTS) == 0);
    CHECK(mini_game::flip_card(1000) == 0);
    REQUIRE(commands.size() == 2);
    for (const auto& sent : commands)
    {
        CHECK(sent.body == kitty_game_v1_ClientEnvelope_mini_game_command_tag);
        CHECK(sent.command.which_command == FLIP);
        CHECK_FALSE(sent.has_operation);
    }
    CHECK(commands[0].command.command.flip_card.slot == 0);
    CHECK(commands[1].command.command.flip_card.slot == 29);
    CHECK(field().mini_game_.at(2) == FLIP);

    field().active_ = false;
    CHECK(mini_game::flip_card(3) == 0);
    field().active_ = true;
    connected = false;
    CHECK(mini_game::flip_card(3) == 0);
    CHECK(field().mini_game_.size() == 2);
}

TEST_CASE("Card grids size to the deck and keep 3:4 cards inside their area")
{
    CHECK(MatchCardBoard::grid(0) == std::pair{0, 0});
    CHECK(MatchCardBoard::grid(12) == std::pair{4, 3});
    CHECK(MatchCardBoard::grid(20) == std::pair{5, 4});
    CHECK(MatchCardBoard::grid(30) == std::pair{6, 5});
    CHECK(MatchCardBoard::grid(2) == std::pair{2, 1});

    MatchCardBoard board;
    // 7 px units: 42x56 cards, 7 px gaps, centred in 300x200.
    board.set_area({0, 300, 0, 200}, 12);
    CHECK(board.bounds() == Rectangle<int16_t>(55, 244, 9, 191));
    CHECK(board.card_bounds(0) == Rectangle<int16_t>(55, 97, 9, 65));
    CHECK(board.card_bounds(5) == Rectangle<int16_t>(104, 146, 72, 128));
    CHECK(board.card_bounds(11) == Rectangle<int16_t>(202, 244, 135, 191));
    CHECK(board.card_bounds(12).empty());
    CHECK(board.slot_at(center(board.card_bounds(5))) == 5u);
    CHECK(board.slot_at({55, 9}) == 0u);
    CHECK_FALSE(board.slot_at({100, 20})); // The gap between cards 0 and 1.
    CHECK_FALSE(board.slot_at({54, 20}));
    CHECK_FALSE(board.slot_at({250, 190}));

    for (const size_t slots : {size_t{12}, size_t{20}, size_t{30}})
    {
        CAPTURE(slots);
        board.set_area({10, 410, 20, 320}, slots);
        CHECK(inside({10, 410, 20, 320}, board.bounds()));
        for (uint32_t slot = 0; slot < slots; ++slot)
        {
            const auto card = board.card_bounds(slot);
            CHECK(inside(board.bounds(), card));
            CHECK(card.width() * 4 == card.height() * 3);
            if (slot) CHECK_FALSE(overlap(card, board.card_bounds(slot - 1)));
        }
        CHECK(board.card_bounds(static_cast<uint32_t>(slots)).empty());
    }

    // Too small for 6 px cards, or no deck: no board.
    board.set_area({0, 40, 0, 40}, 30);
    CHECK(board.bounds().empty());
    CHECK_FALSE(board.slot_at({5, 5}));
    board.set_area({0, 300, 0, 200}, 0);
    CHECK(board.bounds().empty());
}

TEST_CASE("Face-down cards and the last unmatched pair may be turned; turned and matched cards may not")
{
    CHECK(MatchCardBoard::flippable(Cells(12), 0));
    CHECK(MatchCardBoard::flippable(Cells(12), 11));
    CHECK_FALSE(MatchCardBoard::flippable(Cells(12), 12));
    CHECK_FALSE(MatchCardBoard::flippable({}, 0));

    // A first card this turn stays up.
    const auto first = faces(12, {{3, 5}});
    CHECK_FALSE(MatchCardBoard::flippable(first, 3));
    CHECK(MatchCardBoard::flippable(first, 4));

    // The last turn's mismatch turns back on the next flip, so either card may be picked.
    const auto mismatch = faces(12, {{3, 5}, {7, 2}, {1, 4}, {9, 4}});
    CHECK(MatchCardBoard::flippable(mismatch, 3));
    CHECK(MatchCardBoard::flippable(mismatch, 7));
    CHECK_FALSE(MatchCardBoard::flippable(mismatch, 1)); // Matched.
    CHECK_FALSE(MatchCardBoard::flippable(mismatch, 9));
    CHECK(MatchCardBoard::flippable(mismatch, 0));

    // A matched pair beside a first card: only face-down cards.
    const auto matched = faces(12, {{1, 4}, {9, 4}, {3, 5}});
    CHECK_FALSE(MatchCardBoard::flippable(matched, 1));
    CHECK_FALSE(MatchCardBoard::flippable(matched, 3));
    CHECK(MatchCardBoard::flippable(matched, 2));
}

TEST_CASE("Cards draw backs face down, numbers face up, and an outline on the hovered card")
{
    test_support::HudFixture hud;
    MatchCardBoard board;
    board.set_area({0, 300, 0, 200}, 12);

    test_support::drawn_text.clear();
    board.draw(Cells(12));
    CHECK(test_support::drawn_text.empty());
    CHECK_FALSE(test_support::rgba_draws.empty());

    // A face up, a matched pair muted, and an invalid face drawn blank.
    test_support::drawn_text.clear();
    board.draw(faces(12, {{0, 15}, {1, 4}, {2, 4}, {3, 16}}));
    CHECK(test_support::drawn_text == std::vector<std::string>{"15", "4", "4"});

    test_support::rgba_draws.clear();
    board.draw(Cells(12));
    const auto plain = test_support::rgba_draws.size();
    test_support::rgba_draws.clear();
    board.draw(Cells(12), 5u);
    CHECK(test_support::rgba_draws.size() > plain);

    // Fewer cells than the grid draws only those; an unplaced board draws nothing.
    test_support::drawn_text.clear();
    board.draw(faces(2, {{0, 1}, {1, 2}}));
    CHECK(test_support::drawn_text == std::vector<std::string>{"1", "2"});
    MatchCardBoard none;
    test_support::rgba_draws.clear();
    none.draw(Cells(12));
    CHECK(test_support::rgba_draws.empty());
}

TEST_CASE("A Match Cards room shows the card grid; the mover turns playable cards, once per press")
{
    Fixture fixture;
    auto spec = card_room();
    show(spec);
    auto& game = open_window();
    CHECK(game.full_title == "Match Cards - Cards");
    CHECK(game.omok().bounds().empty());
    CHECK(inside(game.content(), game.cards().bounds()));
    CHECK_FALSE(game.cards().card_bounds(11).empty());
    CHECK(game.state_line() == "Your turn - 30s");
    CHECK(game.button_rows() == ProbeGame::Rows{{ProbeGame::DRAW}, {ProbeGame::GIVE_UP, ProbeGame::LEAVE_BUTTON}});
    CHECK_FALSE(game.shown(ProbeGame::UNDO_BUTTON));

    // A tap off the grid sends nothing; a card sends its slot once per press.
    game.tap({static_cast<int16_t>(game.cards().bounds().r() + 2), center(game.cards().bounds()).y()});
    CHECK(commands.empty());
    tap_card(game, 4);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == FLIP);
    CHECK(commands[0].command.command.flip_card.slot == 4);
    game.send_cursor(true, center(game.cards().card_bounds(5)));
    CHECK(commands.size() == 1); // Pending.
    field().mini_game_result(1, REJECTED);
    CHECK(game.note_line() == "You cannot turn that card over.");
    CHECK(game.note_refused());
    CHECK(statuses.back() == std::make_pair(Text::RED, std::string("You cannot turn that card over.")));
    ++test_support::cursor_press_id;
    game.send_cursor(true, center(game.cards().card_bounds(4)));
    game.send_cursor(true, center(game.cards().card_bounds(4)));
    REQUIRE(commands.size() == 2);
    field().mini_game_result(2, ACCEPTED);
    CHECK(game.note_line().empty());

    // The first card is up: it cannot be turned again; another can.
    spec.cells = faces(12, {{4, 3}});
    show(spec);
    game.update();
    tap_card(game, 4);
    CHECK(commands.size() == 2);
    CHECK(game.drew("3"));
    tap_card(game, 6);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2].command.command.flip_card.slot == 6);
    field().mini_game_result(3, ACCEPTED);

    // A mismatch passes the turn: the opponent's turn turns nothing.
    spec.cells = faces(12, {{4, 3}, {6, 5}});
    spec.turn = FRIEND;
    show(spec);
    game.update();
    CHECK(game.state_line() == "Friend's turn - 30s");
    tap_card(game, 0);
    CHECK(commands.size() == 3);

    // Back on the player's turn the shown mismatch may be picked; a matched card may not.
    spec.cells = faces(12, {{4, 3}, {6, 5}, {0, 2}, {1, 2}});
    spec.guest_score = 1;
    spec.turn = OWNER;
    show(spec);
    game.update();
    tap_card(game, 0);
    CHECK(commands.size() == 3);
    tap_card(game, 6);
    REQUIRE(commands.size() == 4);
    CHECK(commands[3].command.command.flip_card.slot == 6);

    // Outside a round nothing is turned.
    field().mini_game_result(4, ACCEPTED);
    spec.turn = 0;
    show(spec);
    game.update();
    tap_card(game, 8);
    CHECK(commands.size() == 4);
}

TEST_CASE("Match Cards plates show each seat's matched pairs on a card")
{
    Fixture fixture;
    auto spec = card_room();
    spec.owner_score = 4;
    spec.guest_score = 7;
    show(spec);
    auto& game = open_window();
    CHECK(game.drew("4"));
    CHECK(game.drew("7"));
    CHECK(game.drew("Player"));
    CHECK(game.drew("Wins 2  Draws 1  Losses 0"));

    // No guest: an open seat with no count.
    spec.guest = 0;
    spec.turn = 0;
    show(spec);
    game.update();
    CHECK(game.drew("Open seat"));
    CHECK_FALSE(game.drew("7"));

    // Omok plates draw no counts.
    RoomSpec omok;
    omok.owner_score = 4;
    show(omok);
    game.update();
    CHECK_FALSE(game.drew("4"));
}

TEST_CASE("The Match Cards timer runs per attempt: a match or a new mover restarts it, a first card does not")
{
    Fixture fixture;
    auto spec = card_room();
    show(spec);
    auto& game = open_window();
    game.tick(10000);
    CHECK(game.seconds_left() == 20);

    // The first card of the attempt keeps the count.
    spec.cells = faces(12, {{0, 1}});
    show(spec);
    game.update();
    CHECK(game.seconds_left() == 20);

    // A match keeps the turn and restarts it.
    spec.cells = faces(12, {{0, 1}, {5, 1}});
    spec.owner_score = 1;
    show(spec);
    game.update();
    CHECK(game.seconds_left() == 30);

    // At zero the mover passes once.
    game.tick(30000);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].command.which_command == SKIP);
    game.tick(5000);
    CHECK(commands.size() == 1);
    field().mini_game_result(1, ACCEPTED);

    // The opponent's turn restarts the count and is never passed here.
    spec.turn = FRIEND;
    show(spec);
    game.update();
    CHECK(game.seconds_left() == 30);
    game.tick(40000);
    CHECK(commands.size() == 1);
}

TEST_CASE("Match Cards results and refusals read from the player's seat")
{
    Fixture fixture;
    auto spec = card_room();
    spec.cells = faces(12, {{0, 1}, {1, 1}, {2, 2}, {3, 2}, {4, 3}, {5, 3}, {6, 4}, {7, 4}, {8, 5}, {9, 5}, {10, 6},
        {11, 6}});
    spec.owner_score = 4;
    spec.guest_score = 2;
    spec.turn = 0;
    show(spec);
    auto& game = open_window();
    const auto OWNER_WON = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_OWNER_WON;
    const auto GUEST_WON = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_GUEST_WON;
    const auto DRAW_OUTCOME = kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_DRAW;

    ended(spec, OWNER_WON);
    CHECK(game.banner_line() == "You win!");
    CHECK(game.drew("You win!"));
    CHECK(game.drew("6")); // The final grid stays under the banner.
    field().owner_ = FRIEND;
    ended(spec, OWNER_WON);
    CHECK(game.banner_line() == "You lose.");
    ended(spec, GUEST_WON, true);
    CHECK(game.banner_line() == "Player gave up. You win!");
    field().owner_ = OWNER;
    ended(spec, DRAW_OUTCOME);
    CHECK(game.banner_line() == "The game is a draw.");
    CHECK(statuses.back() == std::make_pair(Text::WHITE, std::string("The game is a draw.")));

    // The next round deals a face-down deck and clears the banner.
    auto next = card_room();
    show(next);
    game.update();
    CHECK(game.banner_line().empty());
    CHECK_FALSE(game.drew("6"));

    // Each refusal of a flip is the window's red note and a red status line.
    const std::vector<std::pair<kitty_game_v1_MiniGameCommandStatus, std::string>> refusals{
        {REJECTED, "You cannot turn that card over."}, {DEAD, "You cannot play while dead."},
        {NOT_ALLOWED, "That is not allowed here."}, {UNAVAILABLE, "That room is no longer open."},
        {WRONG_PASSWORD, "The password is incorrect."}, {UNSPECIFIED, "You cannot turn that card over."}};
    for (const auto& [status, text] : refusals)
    {
        CAPTURE(text);
        tap_card(game, 2);
        REQUIRE(game.pending_request() == next_sequence);
        field().mini_game_result(next_sequence, status);
        CHECK(game.pending_request() == 0);
        CHECK(game.note_line() == text);
        CHECK(game.note_refused());
        CHECK(statuses.back() == std::make_pair(Text::RED, text));
    }

    // A Match Cards create without the set is refused like Omok's.
    CHECK(mini_game::refusal_text(CREATE, NOT_ALLOWED) == "You cannot open a game room here.");
}

TEST_CASE("Card grids, plates and buttons fit the content at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
        for (const size_t slots : {size_t{12}, size_t{20}, size_t{30}})
        {
            CAPTURE(view.width);
            CAPTURE(slots);
            Fixture fixture;
            viewport(view.width, view.height, view.touch);
            show(card_room(slots));
            auto& game = open_window();
            const auto content = game.content(), grid = game.cards().bounds();
            CHECK(inside(content, grid));
            for (uint32_t slot = 0; slot < slots; ++slot)
            {
                const auto card = game.cards().card_bounds(slot);
                CHECK(inside(grid, card));
                CHECK(card.width() >= Constants::ui_pixels(16));
            }
            CHECK(game.cards().card_bounds(static_cast<uint32_t>(slots)).empty());
            for (const bool guest : {false, true})
            {
                CHECK(inside(content, game.seat_rect(guest)));
                CHECK_FALSE(overlap(grid, game.seat_rect(guest)));
            }
            for (const auto& row : game.button_rows())
                for (const auto id : row)
                {
                    CHECK(inside(content, game.area(id)));
                    CHECK_FALSE(overlap(grid, game.area(id)));
                }
        }
}
