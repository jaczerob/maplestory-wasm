#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support/char_info_data_stub.h"
#include "support/hud_doubles.h"

// Tests mark the typed field active, swap the UI state and read the invitation dialog.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIMessenger.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Messenger.h"
#include "client/Net/SocialState.h"
#include "client/Net/TypedField.h"
#undef private

using namespace jrc;
using game::SocialState;
using game::TypedField;

namespace
{
    // One sent command, with its strings copied before the caller's buffers go away.
    struct Command
    {
        pb_size_t body;
        std::string name;
        int32_t room = 0;
        bool operator==(const Command& o) const { return body == o.body && name == o.name && room == o.room; }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, kitty_game_v1_ChatChannel>> said;
    std::vector<std::pair<std::string, UIChatbar::LineType>> status_lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;
    bool statusbar_present = false;

    constexpr pb_size_t CREATE = kitty_game_v1_ClientEnvelope_create_messenger_room_tag;
    constexpr pb_size_t INVITE = kitty_game_v1_ClientEnvelope_invite_to_messenger_tag;
    constexpr pb_size_t JOIN = kitty_game_v1_ClientEnvelope_join_messenger_room_tag;
    constexpr pb_size_t DECLINE = kitty_game_v1_ClientEnvelope_decline_messenger_invite_tag;
    constexpr pb_size_t LEAVE = kitty_game_v1_ClientEnvelope_leave_messenger_room_tag;
    constexpr auto MESSENGER_CHAT = kitty_game_v1_ChatChannel_CHAT_CHANNEL_MESSENGER;

    // Keeps the elements it is given so the window and dialog open for real; the status bar is an inert stand-in
    // whose send_chatline the test records.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override
        {
            if (type == UIElement::STATUSBAR)
            {
                alignas(UIStatusbar) static unsigned char storage[sizeof(UIStatusbar)];
                return statusbar_present ? reinterpret_cast<UIStatusbar*>(storage) : nullptr;
            }
            return elements[type].get();
        }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };
}

// TypedField's socket and chat send: the messenger seam's real envelope builders run against them.
namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        Command sent{cmd.which_body};
        switch (cmd.which_body) {
        case INVITE: sent.name = cmd.body.invite_to_messenger.name; break;
        case JOIN: sent.room = cmd.body.join_messenger_room.room_id; break;
        case DECLINE: sent.room = cmd.body.decline_messenger_invite.room_id; break;
        default: break;
        }
        commands.push_back(sent);
        return connected ? next_sequence++ : 0;
    }

    void TypedField::say(const std::string& text, kitty_game_v1_ChatChannel channel) { said.emplace_back(text, channel); }
}

namespace jrc
{
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type) { status_lines.emplace_back(line, type); }
}

namespace
{
    struct MemberSpec { int32_t id; const char* name; int32_t position, channel; };

    constexpr int32_t OWNER = 7, FRIEND = 8, OTHER = 9, ROOM = 1;
    const std::vector<MemberSpec> PAIR{{OWNER, "Player", 0, 1}, {FRIEND, "Friend", 1, 2}};
    const std::vector<MemberSpec> FULL{{OWNER, "Player", 0, 1}, {FRIEND, "Friend", 1, 2}, {OTHER, "Third", 2, 3}};

    // Applies a messenger section built from temporaries, so the model must keep its own copy.
    bool apply_room(const std::vector<MemberSpec>& members = PAIR, int32_t room = ROOM)
    {
        std::vector<kitty_game_v1_MessengerMember> list;
        for (const auto& m : members) list.push_back({m.id, const_cast<char*>(m.name), m.position, m.channel});
        kitty_game_v1_OwnerSocial social{};
        social.has_messenger = true;
        social.messenger.has_room = true;
        social.messenger.room.room_id = room;
        social.messenger.room.members_count = static_cast<pb_size_t>(list.size());
        social.messenger.room.members = list.data();
        return SocialState::get().apply(social);
    }

    // Replaces the messenger section with only an invitation, or with nothing.
    bool apply_invite(int32_t room, int32_t inviter = FRIEND, const char* inviter_name = "Friend")
    {
        kitty_game_v1_OwnerSocial social{};
        social.has_messenger = true;
        social.messenger.has_invite = room != 0;
        social.messenger.invite = {room, inviter, const_cast<char*>(inviter_name)};
        return SocialState::get().apply(social);
    }

    bool clear_messenger() { return apply_invite(0); }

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
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    TestState& ui_state() { return static_cast<TestState&>(*UI::get().state); }
    TypedField& field() { return TypedField::get(); }

    class ProbeMessenger : public UIMessenger
    {
    public:
        static constexpr uint16_t OPEN = BT_OPEN, JOIN_BUTTON = BT_JOIN, DECLINE_BUTTON = BT_DECLINE,
            INVITE_BUTTON = BT_INVITE, LEAVE_BUTTON = BT_LEAVE, SEND = BT_SEND;
        static constexpr uint16_t ALL[] = {BT_OPEN, BT_JOIN, BT_DECLINE, BT_INVITE, BT_LEAVE, BT_SEND};

        using UIMessenger::button_pressed;
        using UIMessenger::chat_rect;
        using UIMessenger::content;
        using UIMessenger::in_room;
        using UIMessenger::invited;
        using UIMessenger::log_rect;
        using UIMessenger::name_rect;
        using UIMessenger::seat_rect;
        using UIMessenger::seats;
        using UIMessenger::shown_lines;
        using UIMessenger::status;
        using UIMessenger::type_chat;
        using UIMessenger::type_name;

        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        std::vector<uint16_t> shown_buttons() const
        {
            std::vector<uint16_t> ids;
            for (const auto id : ALL)
                if (shown(id)) ids.push_back(id);
            return ids;
        }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        const std::string& chat_draft() const { return chat_field.get_text(); }
        const std::string& name_draft() const { return name_field.get_text(); }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    ProbeMessenger& window()
    {
        auto element = UI::get().get_element<UIMessenger>();
        REQUIRE(element);
        return static_cast<ProbeMessenger&>(*element);
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            SocialState::get().clear();
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            said.clear();
            status_lines.clear();
            next_sequence = 1;
            connected = true;
            statusbar_present = false;
            field() = TypedField{};
            field().active_ = true;
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    using Buttons = std::vector<uint16_t>;
}

TEST_CASE("The social model keeps its own copy of the messenger section and replaces it when present")
{
    Fixture fixture;
    const auto before = SocialState::get().revision();
    REQUIRE(apply_room());
    CHECK(SocialState::get().revision() > before);
    const auto& state = SocialState::get().messenger();
    REQUIRE(state.has_room);
    CHECK_FALSE(state.has_invite);
    CHECK(state.room.room_id == ROOM);
    REQUIRE(state.room.members_count == 2);
    CHECK(std::string(state.room.members[1].name) == "Friend");
    CHECK(state.room.members[1].position == 1);
    CHECK(state.room.members[1].channel_id == 2);

    // A change without the messenger keeps it; an invitation-only section replaces it; an empty one clears it.
    kitty_game_v1_OwnerSocial other{};
    other.has_marriage = true;
    REQUIRE(SocialState::get().apply(other));
    CHECK(SocialState::get().messenger().has_room);
    REQUIRE(apply_invite(4, OTHER, "Third"));
    CHECK_FALSE(SocialState::get().messenger().has_room);
    REQUIRE(SocialState::get().messenger().has_invite);
    CHECK(std::string(SocialState::get().messenger().invite.inviter_name) == "Third");
    REQUIRE(clear_messenger());
    CHECK_FALSE(SocialState::get().messenger().has_invite);
    CHECK_FALSE(SocialState::get().messenger().has_room);

    // Invalid UTF-8 fails the copy and keeps the previous section.
    REQUIRE(apply_room());
    REQUIRE_FALSE(apply_room({{OWNER, "\xff\xfe", 0, 1}}));
    CHECK(SocialState::get().messenger().room.members_count == 2);
}

TEST_CASE("Messenger commands send the F21 envelopes and return their sequence")
{
    Fixture fixture;
    CHECK(messenger::create() == 1);
    CHECK(messenger::invite("Friend") == 2);
    CHECK(messenger::join(ROOM) == 3);
    CHECK(messenger::decline(ROOM) == 4);
    CHECK(messenger::leave() == 5);
    const std::vector<Command> expected{{CREATE}, {INVITE, "Friend"}, {JOIN, {}, ROOM}, {DECLINE, {}, ROOM}, {LEAVE}};
    CHECK(commands == expected);
    const auto& pending = field().messenger_;
    REQUIRE(pending.size() == 5);
    CHECK(pending.at(1).accepted == "Opened a messenger room.");
    CHECK(pending.at(2).accepted == "Invited Friend to the messenger.");
    CHECK(pending.at(2).refused == "Friend could not be invited.");
    CHECK(pending.at(3).refused == "That messenger room cannot be joined.");
    CHECK(pending.at(4).accepted == "Declined the messenger invitation.");
    CHECK(pending.at(5).accepted == "You left the messenger room.");
}

TEST_CASE("Messenger commands outside the wire shape or the field send nothing")
{
    Fixture fixture;
    CHECK(messenger::invite("") == 0);
    CHECK(messenger::invite("FourteenChars!") == 0);
    CHECK(messenger::join(0) == 0);
    CHECK(messenger::join(-1) == 0);
    CHECK(messenger::decline(0) == 0);
    CHECK(messenger::decline(-5) == 0);
    CHECK(commands.empty());

    // Bounds: 1- and 13-byte names, room 1.
    CHECK(messenger::invite("A") != 0);
    CHECK(messenger::invite("ThirteenChars") != 0);
    CHECK(messenger::join(1) != 0);
    CHECK(commands.size() == 3);

    field().active_ = false;
    CHECK(messenger::create() == 0);
    CHECK(messenger::leave() == 0);
    CHECK(commands.size() == 3);

    // A refused send records no pending command.
    field().active_ = true;
    connected = false;
    CHECK(messenger::leave() == 0);
    CHECK(field().messenger_.size() == 3);
}

TEST_CASE("Room lines send typed messenger chat up to 256 bytes")
{
    Fixture fixture;
    messenger::say("hi room");
    messenger::say(std::string(messenger::TEXT_LIMIT, 'a'));
    messenger::say(std::string(messenger::TEXT_LIMIT + 1, 'a'));
    REQUIRE(said.size() == 2);
    CHECK(said[0] == std::make_pair(std::string("hi room"), MESSENGER_CHAT));
    CHECK(said[1].first.size() == messenger::TEXT_LIMIT);
    CHECK(commands.empty());
}

TEST_CASE("Results reach the window and the status line once, red for a refusal; unknown replies are ignored")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_room());
    REQUIRE(UI::get().emplace<UIMessenger>());
    auto& panel = window();

    const auto invite = messenger::invite("Third");
    field().messenger_result(invite + 1, true);
    CHECK(status_lines.empty());
    field().messenger_result(invite, true);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("Invited Third to the messenger."), UIChatbar::WHITE));
    CHECK(panel.status() == "Invited Third to the messenger.");
    field().messenger_result(invite, false);
    CHECK(status_lines.size() == 1);

    // A refusal, as from MessengerCommandResult{accepted: false} or a protocol error.
    const auto again = messenger::invite("Nobody");
    field().messenger_result(again, false);
    REQUIRE(status_lines.size() == 2);
    CHECK(status_lines[1] == std::make_pair(std::string("Nobody could not be invited."), UIChatbar::RED));
    CHECK(panel.status() == "Nobody could not be invited.");
    CHECK(panel.drew("Nobody could not be invited."));
    CHECK(field().messenger_.empty());

    // Without the window or the status bar the reply still settles the command.
    ui_state().elements[UIElement::MESSENGER].reset();
    statusbar_present = false;
    const auto leave = messenger::leave();
    field().messenger_result(leave, false);
    CHECK(field().messenger_.empty());
    CHECK(status_lines.size() == 2);
}

TEST_CASE("A new invitation asks once: Join opens the window and joins, Decline and Escape decline")
{
    Fixture fixture;
    REQUIRE(apply_invite(4, FRIEND, "Friend"));
    field().messenger_synced(true);
    auto dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Friend invited you to a messenger room.");
    dialog->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{JOIN, {}, 4});
    CHECK(window().is_active());
    CHECK(window().status() == "Sending...");

    // The same invitation again does not ask; another inviter does, and Escape declines it.
    ui_state().elements[UIElement::NOTICE].reset();
    field().messenger_synced(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(4, OTHER, "Third"));
    field().messenger_synced(true);
    dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Third invited you to a messenger room.");
    dialog->send_key(0, true, true);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{DECLINE, {}, 4});

    // Answering No declines too.
    ui_state().elements[UIElement::NOTICE].reset();
    REQUIRE(apply_invite(5, FRIEND, "Friend"));
    field().messenger_synced(true);
    REQUIRE(UI::get().get_element<UIYesNo>());
    UI::get().get_element<UIYesNo>()->answer(false);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2] == Command{DECLINE, {}, 5});

    // A cleared invitation forgets it, so the same one asks again; a nameless inviter reads as someone.
    ui_state().elements[UIElement::NOTICE].reset();
    REQUIRE(clear_messenger());
    field().messenger_synced(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(5, FRIEND, ""));
    field().messenger_synced(true);
    REQUIRE(UI::get().get_element<UIYesNo>());
    CHECK(UI::get().get_element<UIYesNo>()->message_text == "Someone invited you to a messenger room.");
}

TEST_CASE("A snapshot records its pending invitation without asking")
{
    Fixture fixture;
    REQUIRE(apply_invite(4));
    field().messenger_synced(false);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    field().messenger_synced(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(6));
    field().messenger_synced(true);
    CHECK(UI::get().get_element<UIYesNo>());
    CHECK(commands.empty());
}

TEST_CASE("Room lines keep the last 64; a new room starts empty; a hidden window sends them to the chat log")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_room());
    field().messenger_synced(false);
    const auto start = messenger::received();
    field().messenger_chat("Friend", "hi room");
    REQUIRE(messenger::lines().size() == 1);
    CHECK(messenger::lines()[0] == "Friend: hi room");
    CHECK(messenger::received() == start + 1);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("[Messenger] Friend: hi room"), UIChatbar::WHITE));

    // An open window shows the line instead.
    REQUIRE(UI::get().emplace<UIMessenger>());
    field().messenger_chat("Player", "hello");
    CHECK(status_lines.size() == 1);
    window().deactivate();
    field().messenger_chat("Player", "again");
    CHECK(status_lines.size() == 2);

    for (int i = 0; i < 70; ++i) field().messenger_chat("Friend", std::to_string(i));
    REQUIRE(messenger::lines().size() == messenger::LOG_LIMIT);
    CHECK(messenger::lines().front() == "Friend: 6");
    CHECK(messenger::lines().back() == "Friend: 69");

    // The same room keeps its lines; another room, or none, empties them.
    REQUIRE(apply_room(FULL));
    field().messenger_synced(true);
    CHECK(messenger::lines().size() == messenger::LOG_LIMIT);
    const auto seen = messenger::received();
    REQUIRE(apply_room(PAIR, 2));
    field().messenger_synced(true);
    CHECK(messenger::lines().empty());
    CHECK(messenger::received() > seen);
    field().messenger_chat("Friend", "new");
    REQUIRE(clear_messenger());
    field().messenger_synced(true);
    CHECK(messenger::lines().empty());

    // A field clear empties the log with the rest of the field.
    field().messenger_chat("Friend", "late");
    field() = TypedField{};
    CHECK(messenger::lines().empty());
}

TEST_CASE("Outside a room the window offers Open and says so; Open sends once per press")
{
    Fixture fixture;
    ProbeMessenger panel;
    CHECK_FALSE(panel.in_room());
    CHECK_FALSE(panel.invited());
    CHECK(panel.shown_buttons() == Buttons{ProbeMessenger::OPEN});
    CHECK(panel.status().empty());
    CHECK(panel.drew("You are not in a messenger room."));
    CHECK_FALSE(panel.drew("Message"));
    CHECK(panel.chat_rect().empty());
    CHECK(panel.name_rect().empty());

    panel.press(ProbeMessenger::OPEN);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{CREATE});
    CHECK(panel.status() == "Sending...");

    // Hidden actions pressed directly send nothing.
    for (const auto id : {ProbeMessenger::JOIN_BUTTON, ProbeMessenger::DECLINE_BUTTON, ProbeMessenger::INVITE_BUTTON,
             ProbeMessenger::LEAVE_BUTTON, ProbeMessenger::SEND})
        panel.button_pressed(id);
    CHECK(commands.size() == 1);
    CHECK(said.empty());

    connected = false;
    panel.press(ProbeMessenger::OPEN);
    CHECK(panel.status() == "The messenger command could not be sent.");
    CHECK(panel.drew("The messenger command could not be sent."));
}

TEST_CASE("A pending invitation shows as a card with Join and Decline")
{
    Fixture fixture;
    REQUIRE(apply_invite(4, FRIEND, "Friend"));
    ProbeMessenger panel;
    CHECK(panel.invited());
    CHECK(panel.drew("Friend invited you to a messenger room."));
    CHECK(panel.shown_buttons() == Buttons{ProbeMessenger::OPEN, ProbeMessenger::JOIN_BUTTON, ProbeMessenger::DECLINE_BUTTON});
    panel.press(ProbeMessenger::DECLINE_BUTTON);
    panel.press(ProbeMessenger::JOIN_BUTTON);
    const std::vector<Command> expected{{DECLINE, {}, 4}, {JOIN, {}, 4}};
    CHECK(commands == expected);

    // Inside a room a stale invitation is not offered.
    REQUIRE(apply_room());
    kitty_game_v1_OwnerSocial both{};
    both.has_messenger = true;
    both.messenger = SocialState::get().messenger();
    both.messenger.has_invite = true;
    both.messenger.invite = {9, OTHER, const_cast<char*>("Third")};
    REQUIRE(SocialState::get().apply(both));
    panel.update();
    CHECK(panel.in_room());
    CHECK_FALSE(panel.invited());
    CHECK_FALSE(panel.shown(ProbeMessenger::JOIN_BUTTON));
}

TEST_CASE("In a room the window shows seats by position, open seats, Invite, Leave and the chat field")
{
    Fixture fixture;
    REQUIRE(apply_room({{FRIEND, "Friend", 2, 2}, {OWNER, "Player", 0, 1}, {99, "Ghost", 3, 1}, {98, "Lost", -1, 1}}));
    viewport(1280, 720);
    ProbeMessenger panel;
    CHECK(panel.in_room());
    CHECK(panel.seats()[0].name == "Player");
    CHECK(panel.seats()[0].detail == "Channel 1");
    CHECK(panel.seats()[1].name.empty());
    CHECK(panel.seats()[2].name == "Friend");
    CHECK(panel.seats()[2].detail == "Channel 2");
    CHECK(panel.status() == "1 seat open");
    CHECK(panel.shown_buttons() == Buttons{ProbeMessenger::INVITE_BUTTON, ProbeMessenger::LEAVE_BUTTON, ProbeMessenger::SEND});
    CHECK(panel.drew("Open seat"));
    CHECK(panel.drew("Channel 2"));
    CHECK(panel.drew("Character name"));
    CHECK(panel.drew("Message"));
    CHECK_FALSE(panel.drew("Ghost"));

    REQUIRE(apply_room({{OWNER, "Player", 0, 1}}));
    panel.update();
    CHECK(panel.status() == "2 seats open");

    // A full room hides the invite field.
    REQUIRE(apply_room(FULL));
    panel.update();
    CHECK(panel.status() == "The room is full.");
    CHECK(panel.shown_buttons() == Buttons{ProbeMessenger::LEAVE_BUTTON, ProbeMessenger::SEND});
    CHECK(panel.name_rect().empty());
    CHECK_FALSE(panel.drew("Character name"));
    panel.type_name("Fourth");
    panel.button_pressed(ProbeMessenger::INVITE_BUTTON);
    CHECK(commands.empty());

    panel.press(ProbeMessenger::LEAVE_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{LEAVE});
}

TEST_CASE("Invite sends the trimmed name and clears it; an empty name sends nothing")
{
    Fixture fixture;
    REQUIRE(apply_room());
    ProbeMessenger panel;
    panel.press(ProbeMessenger::INVITE_BUTTON);
    CHECK(commands.empty());
    CHECK(panel.status() == "Enter a character name to invite.");

    panel.type_name("  Third ");
    panel.press(ProbeMessenger::INVITE_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{INVITE, "Third"});
    CHECK(panel.name_draft().empty());
    CHECK(panel.status() == "Sending...");

    // Return without a focused field invites the drafted name when no line is drafted.
    panel.type_name("Fourth");
    panel.send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{INVITE, "Fourth"});
}

TEST_CASE("Send sends the trimmed line and clears it; empty and slash lines send nothing")
{
    Fixture fixture;
    REQUIRE(apply_room());
    ProbeMessenger panel;
    panel.press(ProbeMessenger::SEND);
    panel.type_chat("   ");
    panel.press(ProbeMessenger::SEND);
    CHECK(said.empty());
    CHECK(panel.status() == "1 seat open");

    panel.type_chat("  hi room ");
    panel.press(ProbeMessenger::SEND);
    REQUIRE(said.size() == 1);
    CHECK(said[0] == std::make_pair(std::string("hi room"), MESSENGER_CHAT));
    CHECK(panel.chat_draft().empty());

    panel.type_chat("/w Friend hi");
    panel.press(ProbeMessenger::SEND);
    CHECK(said.size() == 1);
    CHECK(panel.status() == "Messenger lines cannot start with /.");
    CHECK(panel.chat_draft() == "/w Friend hi");

    // Return sends a drafted line before a drafted name.
    panel.type_chat("again");
    panel.type_name("Third");
    panel.send_key(KeyAction::RETURN, true, false);
    REQUIRE(said.size() == 2);
    CHECK(said[1].first == "again");
    CHECK(commands.empty());
    CHECK(panel.name_draft() == "Third");

    // Escape closes the window without leaving the room.
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
    CHECK(commands.empty());
}

TEST_CASE("The log shows the room's lines, newest last, and refreshes on update")
{
    Fixture fixture;
    REQUIRE(apply_room());
    field().messenger_synced(false);
    viewport(1280, 720);
    ProbeMessenger panel;
    CHECK(panel.shown_lines() == 0);
    field().messenger_chat("Friend", "first");
    field().messenger_chat("Player", "second");
    panel.update();
    CHECK(panel.shown_lines() == 2);
    CHECK(panel.drew("Friend: first"));
    CHECK(panel.drew("Player: second"));

    // Only the newest lines that fit are drawn.
    for (int i = 0; i < 60; ++i) field().messenger_chat("Friend", "line " + std::to_string(i));
    panel.update();
    CHECK(panel.shown_lines() >= 1);
    CHECK(panel.shown_lines() < messenger::lines().size());
    CHECK(panel.drew("Friend: line 59"));
    CHECK_FALSE(panel.drew("Friend: first"));
}

TEST_CASE("Room changes refresh on update and switch between room and none; replies outlast them")
{
    Fixture fixture;
    REQUIRE(apply_room());
    ProbeMessenger panel;
    panel.type_chat("Half typed");
    panel.type_name("Half");
    REQUIRE(clear_messenger());
    panel.update();
    CHECK_FALSE(panel.in_room());
    CHECK(panel.shown_buttons() == Buttons{ProbeMessenger::OPEN});
    CHECK(panel.chat_draft().empty());
    CHECK(panel.name_draft().empty());
    CHECK(panel.status().empty());

    panel.result("Joined the messenger room.", false);
    REQUIRE(apply_room());
    panel.update();
    CHECK(panel.in_room());
    CHECK(panel.status() == "Joined the messenger room.");
}

TEST_CASE("Seats, the log, fields and buttons fit the content as 44 px targets at desktop and phone sizes")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        const int16_t target = Constants::ui_pixels(44);
        {
            REQUIRE(apply_room());
            ProbeMessenger panel;
            const auto content = panel.content();
            for (size_t seat = 0; seat < messenger::SEATS; ++seat)
            {
                CAPTURE(seat);
                CHECK(inside(content, panel.seat_rect(seat)));
                if (seat) CHECK(panel.seat_rect(seat).l() > panel.seat_rect(seat - 1).r());
            }
            const auto log = panel.log_rect();
            CHECK(inside(content, log));
            CHECK(log.height() >= Constants::ui_pixels(16));
            CHECK(log.t() > panel.seat_rect(0).b());
            const std::vector<Rectangle<int16_t>> row{panel.name_rect(), panel.area(ProbeMessenger::INVITE_BUTTON),
                panel.area(ProbeMessenger::LEAVE_BUTTON)};
            const std::vector<Rectangle<int16_t>> footer{panel.chat_rect(), panel.area(ProbeMessenger::SEND)};
            for (const auto& line : {row, footer})
                for (size_t i = 0; i < line.size(); ++i)
                {
                    CAPTURE(i);
                    CHECK(inside(content, line[i]));
                    CHECK(line[i].height() >= target);
                    CHECK(line[i].width() >= target);
                    CHECK(line[i].t() > log.b());
                    if (i) CHECK(line[i].l() > line[i - 1].r());
                }
            CHECK(footer[0].t() > row[0].b());

            // A tap anywhere in a field's box focuses it.
            panel.tap({static_cast<int16_t>(panel.chat_rect().r() - 2), center(panel.chat_rect()).y()});
            CHECK(panel.chat_field.get_state() == Textfield::FOCUSED);
        }
        {
            REQUIRE(apply_invite(4));
            ProbeMessenger panel;
            const auto content = panel.content();
            const auto open = panel.area(ProbeMessenger::OPEN);
            CHECK(inside(content, open));
            CHECK(open.height() >= target);
            for (const auto id : {ProbeMessenger::JOIN_BUTTON, ProbeMessenger::DECLINE_BUTTON})
            {
                CHECK(inside(content, panel.area(id)));
                CHECK(panel.area(id).height() >= target);
                CHECK(panel.area(id).b() < open.t());
            }
            CHECK(panel.area(ProbeMessenger::DECLINE_BUTTON).r() < panel.area(ProbeMessenger::JOIN_BUTTON).l());
        }
    }
}

namespace
{
    // A room whose members at positions 0 and 1 carry looks; the third member has none.
    bool apply_looks()
    {
        kitty_game_v1_EquippedItem owner_items[] = {{1302000, -11}, {1702000, -111}};
        kitty_game_v1_MessengerMember members[] = {
            {OWNER, const_cast<char*>("Player"), 0, 1, true, {1, 2, 21000, 31000, 2, owner_items}},
            {FRIEND, const_cast<char*>("Friend"), 1, 2, true, {0, 0, 20000, 30000, 0, nullptr}},
            {OTHER, const_cast<char*>("Third"), 2, 3}};
        kitty_game_v1_OwnerSocial social{};
        social.has_messenger = true;
        social.messenger.has_room = true;
        social.messenger.room.room_id = ROOM;
        social.messenger.room.members_count = 3;
        social.messenger.room.members = members;
        return SocialState::get().apply(social);
    }
}

TEST_CASE("A declined messenger invitation prints one line naming the invitee, a nameless one prints nothing")
{
    Fixture fixture;
    statusbar_present = true;
    field().messenger_declined({const_cast<char*>("Carol")});
    field().messenger_declined({nullptr});
    field().messenger_declined({const_cast<char*>("")});
    using Lines = std::vector<std::pair<std::string, UIChatbar::LineType>>;
    CHECK(status_lines == Lines{{"Carol declined your messenger invitation.", UIChatbar::WHITE}});
    CHECK(commands.empty());

    statusbar_present = false;
    status_lines.clear();
    field().messenger_declined({const_cast<char*>("Carol")});
    CHECK(status_lines.empty());
}

TEST_CASE("Members with a look stand on their seat plates, members without one show only their name")
{
    Fixture fixture;
    test_support::reset_char_info_data();
    viewport(1280, 720);
    REQUIRE(apply_looks());
    ProbeMessenger panel;
    REQUIRE(panel.in_room());
    CHECK(panel.seats()[0].look.has_value());
    CHECK(panel.seats()[1].look.has_value());
    CHECK_FALSE(panel.seats()[2].look.has_value());
    REQUIRE(test_support::built_looks.size() == 2);
    const auto& owner = test_support::built_looks[0];
    CHECK(owner.female);
    CHECK(owner.skin == 2);
    CHECK(owner.faceid == 21000);
    CHECK(owner.hairid == 31000);
    CHECK(owner.equips.at(11) == 1702000);
    CHECK(owner.maskedequips.at(11) == 1302000);
    CHECK_FALSE(test_support::built_looks[1].female);

    // Plates grow by the avatar band; avatars stand on the name band, inside their plate.
    const auto plate = panel.seat_rect(0);
    CHECK(plate.height() > Constants::ui_pixels(44));
    test_support::look_draws.clear();
    CHECK(panel.drew("Friend"));
    REQUIRE(test_support::look_draws.size() == 2);
    for (size_t seat = 0; seat < 2; ++seat)
    {
        CAPTURE(seat);
        const auto feet = test_support::look_draws[seat];
        const auto bounds = panel.seat_rect(seat);
        CHECK(feet.x() == bounds.get_horizontal().center());
        CHECK(feet.y() > bounds.t());
        CHECK(feet.y() < bounds.b());
    }
}

TEST_CASE("A room without looks, or a window too short for them, keeps the plain seat plates")
{
    Fixture fixture;
    test_support::reset_char_info_data();
    viewport(1280, 720);
    REQUIRE(apply_room());
    {
        ProbeMessenger panel;
        CHECK(panel.seat_rect(0).height() == Constants::ui_pixels(44));
        CHECK(test_support::built_looks.empty());
        test_support::look_draws.clear();
        CHECK(panel.drew("Friend"));
        CHECK(test_support::look_draws.empty());
    }
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        REQUIRE(apply_looks());
        ProbeMessenger panel;
        // Avatars only take room the log can spare: it keeps three lines with them, one without.
        const bool avatars = panel.seat_rect(0).height() > Constants::ui_pixels(44);
        CHECK(panel.log_rect().height() >= (avatars ? 3 : 1) * Constants::ui_pixels(16));
        if (view.width == 1280) CHECK(avatars);
        CHECK(panel.log_rect().t() > panel.seat_rect(0).b());
        CHECK(inside(panel.content(), panel.seat_rect(0)));
    }
}
