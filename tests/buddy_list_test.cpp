#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "support/hud_doubles.h"

// Tests drive the chat composer and mark the typed field active.
#define private public
#include "client/Constants.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIBuddyList.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Buddy.h"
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
        std::string name, group;
        int32_t cid = 0;
        bool operator==(const Command& o) const { return body == o.body && name == o.name && group == o.group && cid == o.cid; }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, kitty_game_v1_ChatChannel>> said;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;
    Textfield* focused = nullptr;

    constexpr pb_size_t ADD = kitty_game_v1_ClientEnvelope_add_buddy_tag;
    constexpr pb_size_t ACCEPT = kitty_game_v1_ClientEnvelope_accept_buddy_request_tag;
    constexpr pb_size_t DECLINE = kitty_game_v1_ClientEnvelope_decline_buddy_request_tag;
    constexpr pb_size_t REMOVE = kitty_game_v1_ClientEnvelope_delete_buddy_tag;
}

// TypedField's socket, chat and party sends: the buddy seam's real envelope builders run against them.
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
        case ADD:
            sent.name = cmd.body.add_buddy.name;
            sent.group = cmd.body.add_buddy.group;
            break;
        case ACCEPT: sent.cid = cmd.body.accept_buddy_request.character_id; break;
        case DECLINE: sent.cid = cmd.body.decline_buddy_request.character_id; break;
        case REMOVE: sent.cid = cmd.body.delete_buddy.character_id; break;
        default: break;
        }
        commands.push_back(sent);
        return connected ? next_sequence++ : 0;
    }

    void TypedField::say(const std::string& text, kitty_game_v1_ChatChannel channel) { said.emplace_back(text, channel); }
    void TypedField::whisper(const std::string&, const std::string&) {}
    void TypedField::find_character(const std::string&) {}
    void TypedField::express(int32_t) {}
    void TypedField::create_party() {}
    void TypedField::leave_party() {}
    void TypedField::invite_party(const std::string&) {}
    void TypedField::answer_party(int32_t, bool) {}
    void TypedField::expel_party(int32_t) {}
    void TypedField::make_party_leader(int32_t) {}
}

namespace jrc
{
    void UI::focus_textfield(Textfield* field) { focused = field; }
    void UI::blur_textfield(Textfield* field) { if (focused == field) focused = nullptr; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    bool AutoBattle::command(const std::string&) { return false; }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    bool Stage::toggle_autobattle() { return false; }
    void UIStatusMessenger::show_party_invite(int32_t, const std::string&) {}
    void UIStatusMessenger::clear_party_invite() {}
}

namespace
{
    struct BuddySpec { int32_t id; const char* name; const char* group; bool online; int32_t channel; };
    struct RequestSpec { int32_t id; const char* name; };

    // Applies a buddy section built from temporaries, so the model must keep its own copy.
    bool apply_buddies(int32_t capacity, const std::vector<BuddySpec>& buddies, const std::vector<RequestSpec>& requests = {})
    {
        std::vector<kitty_game_v1_BuddyEntry> entries;
        for (const auto& b : buddies)
            entries.push_back({b.id, const_cast<char*>(b.name), const_cast<char*>(b.group), b.online, b.channel});
        std::vector<kitty_game_v1_BuddyRequest> pending;
        for (const auto& r : requests) pending.push_back({r.id, const_cast<char*>(r.name)});
        kitty_game_v1_OwnerSocial social{};
        social.has_buddy_list = true;
        social.buddy_list.capacity = capacity;
        social.buddy_list.buddies_count = static_cast<pb_size_t>(entries.size());
        social.buddy_list.buddies = entries.data();
        social.buddy_list.requests_count = static_cast<pb_size_t>(pending.size());
        social.buddy_list.requests = pending.data();
        return SocialState::get().apply(social);
    }

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {1280, 720, false}, {568, 320, true}};

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    class ProbeBuddies : public UIBuddyList
    {
    public:
        static constexpr uint16_t ADD_BUTTON = BT_ADD, ACCEPT_BUTTON = BT_ACCEPT, DECLINE_BUTTON = BT_DECLINE,
            DELETE_BUTTON = BT_DELETE;

        using UIBuddyList::capacity;
        using UIBuddyList::content;
        using UIBuddyList::first_row;
        using UIBuddyList::group_rect;
        using UIBuddyList::name_rect;
        using UIBuddyList::row_rect;
        using UIBuddyList::rows;
        using UIBuddyList::selected_row;
        using UIBuddyList::status;
        using UIBuddyList::type;
        using UIBuddyList::visible_rows;

        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void select(size_t slot) { tap(center(row_rect(slot))); }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            SocialState::get().clear();
            commands.clear();
            said.clear();
            next_sequence = 1;
            connected = true;
            TypedField::get().active_ = true;
            TypedField::get().buddy_.clear();
            viewport(640, 360);
        }
        ~Fixture() { viewport(800, 600); }
    };

    const std::vector<BuddySpec> FRIENDS{
        {8, "Friend", "Default Group", true, 2}, {10, "Away", "Default Group", false, 0}, {12, "Mage", "Party", true, 1}};
}

TEST_CASE("The social model keeps its own copy of each present section and leaves absent ones")
{
    Fixture fixture;
    const auto before = SocialState::get().revision();
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}}));
    CHECK(SocialState::get().revision() > before);
    const auto& list = SocialState::get().buddy_list();
    CHECK(list.capacity == 20);
    REQUIRE(list.buddies_count == 3);
    CHECK(std::string(list.buddies[0].name) == "Friend");
    CHECK(std::string(list.buddies[2].group) == "Party");
    CHECK(list.buddies[0].online);
    CHECK(list.buddies[0].channel_id == 2);
    REQUIRE(list.requests_count == 1);
    CHECK(std::string(list.requests[0].name) == "Asker");

    // A change carrying only the messenger keeps the buddy list.
    kitty_game_v1_OwnerSocial messenger{};
    messenger.has_messenger = true;
    messenger.messenger.has_invite = true;
    messenger.messenger.invite = {1, 7, const_cast<char*>("Player")};
    const auto revision = SocialState::get().revision();
    REQUIRE(SocialState::get().apply(messenger));
    CHECK(SocialState::get().revision() > revision);
    CHECK(SocialState::get().buddy_list().buddies_count == 3);
    REQUIRE(SocialState::get().messenger().has_invite);
    CHECK(std::string(SocialState::get().messenger().invite.inviter_name) == "Player");

    // A present buddy section replaces the list, including an empty one.
    REQUIRE(apply_buddies(30, {}));
    CHECK(SocialState::get().buddy_list().capacity == 30);
    CHECK(SocialState::get().buddy_list().buddies_count == 0);
    CHECK(SocialState::get().buddy_list().requests_count == 0);
    CHECK(SocialState::get().messenger().has_invite);
}

TEST_CASE("A snapshot's sections all land in the model and clear empties every one")
{
    Fixture fixture;
    kitty_game_v1_OwnerSocial social{};
    social.has_buddy_list = social.has_messenger = social.has_guild = social.has_trade = social.has_family =
        social.has_marriage = true;
    social.buddy_list.capacity = 20;
    social.messenger.has_room = true;
    social.messenger.room.room_id = 4;
    social.trade.has_invite = true;
    social.trade.invite.inviter_name = const_cast<char*>("Trader");
    social.marriage = {21, true, 3};
    REQUIRE(SocialState::get().apply(social));
    CHECK(SocialState::get().buddy_list().capacity == 20);
    CHECK(SocialState::get().messenger().room.room_id == 4);
    CHECK(std::string(SocialState::get().trade().invite.inviter_name) == "Trader");
    CHECK(SocialState::get().marriage().partner_id == 21);
    CHECK(SocialState::get().marriage().channel_id == 3);
    CHECK_FALSE(SocialState::get().guild().has_guild);
    CHECK_FALSE(SocialState::get().family().has_family);

    const auto revision = SocialState::get().revision();
    SocialState::get().clear();
    CHECK(SocialState::get().revision() > revision);
    CHECK(SocialState::get().buddy_list().capacity == 0);
    CHECK_FALSE(SocialState::get().messenger().has_room);
    CHECK_FALSE(SocialState::get().trade().has_invite);
    CHECK(SocialState::get().marriage().partner_id == 0);
}

TEST_CASE("A change without sections leaves the model and its revision alone")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS));
    const auto revision = SocialState::get().revision();
    REQUIRE(SocialState::get().apply(kitty_game_v1_OwnerSocial{}));
    CHECK(SocialState::get().revision() == revision);
    CHECK(SocialState::get().buddy_list().buddies_count == 3);
}

TEST_CASE("A section that cannot be copied fails and keeps the previous one")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS));
    // Invalid UTF-8 fails the re-encode (the protocol build validates strings).
    REQUIRE_FALSE(apply_buddies(20, {{8, "\xff\xfe", "Default Group", true, 1}}));
    CHECK(SocialState::get().buddy_list().buddies_count == 3);
    CHECK(std::string(SocialState::get().buddy_list().buddies[0].name) == "Friend");
}

TEST_CASE("Buddy commands send the F21 envelopes and return their sequence")
{
    Fixture fixture;
    CHECK(buddy::add("Friend", "Default Group") == 1);
    CHECK(buddy::accept(7) == 2);
    CHECK(buddy::decline(9) == 3);
    CHECK(buddy::remove(8) == 4);
    const std::vector<Command> expected{{ADD, "Friend", "Default Group"}, {ACCEPT, {}, {}, 7}, {DECLINE, {}, {}, 9},
        {REMOVE, {}, {}, 8}};
    CHECK(commands == expected);
    CHECK(TypedField::get().buddy_ == std::unordered_set<uint64_t>{1, 2, 3, 4});
}

TEST_CASE("Buddy commands outside the wire shape or the field send nothing")
{
    Fixture fixture;
    CHECK(buddy::add("", "Default Group") == 0);
    CHECK(buddy::add("FourteenChars!", "Default Group") == 0);
    CHECK(buddy::add("Friend", "SeventeenLetters!") == 0);
    CHECK(buddy::accept(0) == 0);
    CHECK(buddy::decline(-1) == 0);
    CHECK(buddy::remove(0) == 0);
    CHECK(commands.empty());

    // Bounds: 13-byte names, 16-byte and empty groups are valid.
    CHECK(buddy::add("ThirteenChars", "SixteenLettersXY") != 0);
    CHECK(buddy::add("Abcd", "") != 0);
    CHECK(commands.size() == 2);

    TypedField::get().active_ = false;
    CHECK(buddy::add("Friend", "Default Group") == 0);
    CHECK(buddy::accept(7) == 0);
    CHECK(commands.size() == 2);

    // A refused send records no pending command.
    TypedField::get().active_ = true;
    connected = false;
    CHECK(buddy::remove(8) == 0);
    CHECK(TypedField::get().buddy_.size() == 2);
}

TEST_CASE("Results reach only commands still pending")
{
    Fixture fixture;
    const auto request = buddy::remove(8);
    TypedField::get().buddy_result(request + 1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(TypedField::get().buddy_.count(request) == 1);
    TypedField::get().buddy_result(request, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_LISTED);
    CHECK(TypedField::get().buddy_.empty());
}

TEST_CASE("Requests come first, then buddies by group with their channel, and the header shows capacity")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, {{12, "Mage", "Party", true, 1}, {8, "Friend", "Default Group", true, 2},
        {10, "Away", "", false, 0}}, {{9, "Asker"}, {11, "Later"}}));
    viewport(1280, 720);
    ProbeBuddies panel;
    REQUIRE(panel.visible_rows() >= 5);
    const auto& rows = panel.rows();
    REQUIRE(rows.size() == 5);
    CHECK(rows[0].request);
    CHECK(rows[0].name == "Asker");
    CHECK(rows[1].name == "Later");
    // An empty group reads as the default group; groups sort by name and keep the server's order inside.
    CHECK(rows[2].name == "Friend");
    CHECK(rows[3].name == "Away");
    CHECK(rows[3].group == buddy::DEFAULT_GROUP);
    CHECK(rows[4].name == "Mage");
    CHECK(panel.capacity() == "3 / 20");
    CHECK(panel.status() == "2 online");

    panel.update();
    CHECK(panel.drew("Asker"));
    CHECK(panel.drew("Wants to be your buddy"));
    CHECK(panel.drew("Default Group - Channel 2"));
    CHECK(panel.drew("Default Group - Offline"));
    CHECK(panel.drew("3 / 20"));
    CHECK(panel.drew("2 online"));
}

TEST_CASE("Without buddies or requests the panel says so")
{
    Fixture fixture;
    ProbeBuddies panel;
    CHECK(panel.rows().empty());
    CHECK(panel.capacity() == "0 / 0");
    CHECK(panel.drew("No buddies yet."));
    CHECK(panel.status() == "0 online");
    panel.select(0);
    CHECK(panel.selected_row() == -1);
}

TEST_CASE("A selected request shows Accept and Decline; a selected buddy shows Delete")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}}));
    ProbeBuddies panel;
    for (const auto id : {ProbeBuddies::ACCEPT_BUTTON, ProbeBuddies::DECLINE_BUTTON, ProbeBuddies::DELETE_BUTTON})
        CHECK_FALSE(panel.shown(id));

    panel.select(0);
    CHECK(panel.selected_row() == 0);
    CHECK(panel.shown(ProbeBuddies::ACCEPT_BUTTON));
    CHECK(panel.shown(ProbeBuddies::DECLINE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeBuddies::DELETE_BUTTON));
    // Accept is the rightmost, both sit on the card.
    CHECK(panel.area(ProbeBuddies::ACCEPT_BUTTON).l() > panel.area(ProbeBuddies::DECLINE_BUTTON).r());
    CHECK(inside(panel.row_rect(0), panel.area(ProbeBuddies::ACCEPT_BUTTON)));
    CHECK(inside(panel.row_rect(0), panel.area(ProbeBuddies::DECLINE_BUTTON)));

    panel.select(1);
    CHECK(panel.selected_row() == 1);
    CHECK_FALSE(panel.shown(ProbeBuddies::ACCEPT_BUTTON));
    CHECK(panel.shown(ProbeBuddies::DELETE_BUTTON));
    CHECK(inside(panel.row_rect(1), panel.area(ProbeBuddies::DELETE_BUTTON)));
    CHECK(commands.empty());
}

TEST_CASE("Accept, Decline and Delete send once for the selected card and show the reply")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}, {11, "Later"}}));
    ProbeBuddies panel;

    panel.select(0);
    panel.press(ProbeBuddies::ACCEPT_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ACCEPT, {}, {}, 9});
    CHECK(panel.status() == "Sending...");
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Asker is now your buddy.");

    panel.select(1);
    panel.press(ProbeBuddies::DECLINE_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{DECLINE, {}, {}, 11});
    panel.result(2, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Declined Later's request.");

    panel.select(2);
    panel.press(ProbeBuddies::DELETE_BUTTON);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2] == Command{REMOVE, {}, {}, 8});
    panel.result(3, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Deleted Friend from your buddies.");
    CHECK(panel.drew("Deleted Friend from your buddies."));
}

TEST_CASE("A refused command shows its reason; repeated and unknown replies change nothing")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}}));
    ProbeBuddies panel;
    panel.select(0);
    panel.press(ProbeBuddies::ACCEPT_BUTTON);
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_LIST_FULL);
    CHECK(panel.status() == "Your buddy list is full.");

    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    panel.result(42, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Your buddy list is full.");

    // A protocol error answers as REJECTED.
    panel.press(ProbeBuddies::DECLINE_BUTTON);
    panel.result(2, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_REJECTED);
    CHECK(panel.status() == "The buddy list could not be changed.");
}

TEST_CASE("Add sends the trimmed name with the typed or default group and clears the name")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS));
    ProbeBuddies panel;

    panel.type("  Newbie ", "");
    panel.press(ProbeBuddies::ADD_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ADD, "Newbie", buddy::DEFAULT_GROUP});
    CHECK(panel.status() == "Sending...");
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Sent a buddy request to Newbie.");

    // The group stays for the next add; the name was cleared, so Add alone sends nothing.
    panel.type("Other", " Guild ");
    panel.press(ProbeBuddies::ADD_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{ADD, "Other", "Guild"});
    panel.press(ProbeBuddies::ADD_BUTTON);
    CHECK(commands.size() == 2);
    CHECK(panel.status() == "Enter a character name to add.");
}

TEST_CASE("Adding a listed name moves that buddy to the group")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS));
    ProbeBuddies panel;
    panel.type("friend", "Party");
    panel.press(ProbeBuddies::ADD_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ADD, "friend", "Party"});
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "Moved friend to Party.");
}

TEST_CASE("Every add refusal reaches the status line")
{
    Fixture fixture;
    ProbeBuddies panel;
    const std::pair<kitty_game_v1_BuddyOutcome, const char*> refusals[] = {
        {kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_LIST_FULL, "Your buddy list is full."},
        {kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_TARGET_LIST_FULL, "That character's buddy list is full."},
        {kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_FOUND, "No character has that name."},
        {kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_REJECTED, "The buddy list could not be changed."}};
    for (const auto& [outcome, text] : refusals)
    {
        CAPTURE(text);
        panel.type("Nobody", "");
        panel.press(ProbeBuddies::ADD_BUTTON);
        panel.result(commands.size(), outcome);
        CHECK(panel.status() == text);
        CHECK(panel.drew(text));
    }
}

TEST_CASE("An unsent command says so and records nothing to answer")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS));
    ProbeBuddies panel;
    connected = false;
    panel.type("Newbie", "");
    panel.press(ProbeBuddies::ADD_BUTTON);
    CHECK(panel.status() == "The buddy command could not be sent.");
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    CHECK(panel.status() == "The buddy command could not be sent.");

    // An inactive field sends nothing at all.
    TypedField::get().active_ = false;
    commands.clear();
    panel.select(0);
    panel.press(ProbeBuddies::DELETE_BUTTON);
    CHECK(commands.empty());
    CHECK(panel.status() == "The buddy command could not be sent.");
}

TEST_CASE("List changes refresh the panel on update and keep the selected card by character")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}}));
    ProbeBuddies panel;
    panel.select(2);
    REQUIRE(panel.rows()[2].name == "Away");

    // The accepted request leaves; Away is now the second card and stays selected.
    REQUIRE(apply_buddies(20, FRIENDS));
    CHECK(panel.rows().size() == 4);
    panel.update();
    REQUIRE(panel.rows().size() == 3);
    CHECK(panel.selected_row() == 1);
    CHECK(panel.rows()[1].name == "Away");
    CHECK(panel.shown(ProbeBuddies::DELETE_BUTTON));
    CHECK(panel.capacity() == "3 / 20");

    // Presence follows the list.
    REQUIRE(apply_buddies(20, {{8, "Friend", "Default Group", false, 0}, {10, "Away", "Default Group", true, 3},
        {12, "Mage", "Party", true, 1}}));
    panel.update();
    CHECK(panel.drew("Default Group - Channel 3"));
    CHECK(panel.status() == "2 online");

    // The selected buddy disappears: the selection and its action clear.
    REQUIRE(apply_buddies(20, {{8, "Friend", "Default Group", true, 2}}));
    panel.update();
    CHECK(panel.selected_row() == -1);
    CHECK_FALSE(panel.shown(ProbeBuddies::DELETE_BUTTON));

    SocialState::get().clear();
    panel.update();
    CHECK(panel.rows().empty());
    CHECK(panel.capacity() == "0 / 0");
}

TEST_CASE("A command reply outlasts the list change that follows it")
{
    Fixture fixture;
    REQUIRE(apply_buddies(20, FRIENDS, {{9, "Asker"}}));
    ProbeBuddies panel;
    panel.select(0);
    panel.press(ProbeBuddies::ACCEPT_BUTTON);
    panel.result(1, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_ACCEPTED);
    REQUIRE(apply_buddies(20, FRIENDS));
    panel.update();
    CHECK(panel.status() == "Asker is now your buddy.");
}

TEST_CASE("Cards, fields and Add fit the content as 44 px targets at desktop and phone sizes")
{
    Fixture fixture;
    std::vector<BuddySpec> many;
    static const std::vector<std::string> names = [] {
        std::vector<std::string> list;
        for (int i = 0; i < 30; ++i) list.push_back("Buddy" + std::to_string(i));
        return list;
    }();
    for (int i = 0; i < 30; ++i) many.push_back({100 + i, names[i].c_str(), "Default Group", i % 2 == 0, 1});
    REQUIRE(apply_buddies(50, many, {{9, "Asker"}}));
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        ProbeBuddies panel;
        const auto content = panel.content();
        const int16_t target = Constants::ui_pixels(44);
        REQUIRE(panel.visible_rows() >= 1);
        CHECK(panel.visible_rows() < panel.rows().size());
        for (size_t slot = 0; slot < panel.visible_rows(); ++slot)
        {
            CAPTURE(slot);
            CHECK(inside(content, panel.row_rect(slot)));
            if (slot) CHECK(panel.row_rect(slot).t() > panel.row_rect(slot - 1).b());
        }
        CHECK(panel.row_rect(panel.visible_rows() - 1).b() < panel.name_rect().t());
        for (const auto& box : {panel.name_rect(), panel.group_rect(), panel.area(ProbeBuddies::ADD_BUTTON)})
        {
            CHECK(inside(content, box));
            CHECK(box.height() >= target);
            CHECK(box.width() >= target);
        }
        CHECK(panel.group_rect().l() > panel.name_rect().r());
        CHECK(panel.area(ProbeBuddies::ADD_BUTTON).l() > panel.group_rect().r());

        // A selected request's buttons are 44 px targets on the card.
        panel.select(0);
        for (const auto id : {ProbeBuddies::ACCEPT_BUTTON, ProbeBuddies::DECLINE_BUTTON})
        {
            CHECK(panel.area(id).height() >= target);
            CHECK(inside(panel.row_rect(0), panel.area(id)));
        }

        // The wheel scrolls to the last card and no further.
        for (int i = 0; i < 40; ++i) panel.send_scroll(-1);
        CHECK(panel.first_row() + panel.visible_rows() == panel.rows().size());
        CHECK_FALSE(panel.shown(ProbeBuddies::ACCEPT_BUTTON));
        for (int i = 0; i < 40; ++i) panel.send_scroll(1);
        CHECK(panel.first_row() == 0);
        CHECK(panel.shown(ProbeBuddies::ACCEPT_BUTTON));
    }
}

TEST_CASE("Every refusal reason has its own text; unknown outcomes read as rejected")
{
    const kitty_game_v1_BuddyOutcome outcomes[] = {kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_LIST_FULL,
        kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_TARGET_LIST_FULL, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_FOUND,
        kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NO_REQUEST, kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_LISTED,
        kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_REJECTED};
    std::set<std::string> texts;
    for (const auto outcome : outcomes) texts.insert(buddy::refusal_text(outcome));
    CHECK(texts.size() == std::size(outcomes));
    const auto rejected = buddy::refusal_text(kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_REJECTED);
    CHECK(buddy::refusal_text(kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_UNSPECIFIED) == rejected);
    CHECK(buddy::refusal_text(static_cast<kitty_game_v1_BuddyOutcome>(99)) == rejected);
    CHECK(buddy::refusal_text(kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NO_REQUEST) == "That buddy request is no longer pending.");
}

TEST_CASE("The chat bar's Buddy tab sends typed buddy chat and relies on the server echo")
{
    Fixture fixture;
    viewport(1280, 720);
    UIChatbar bar{Point<int16_t>{}};
    bar.set_layout(UnifiedHudLayout::current());
    bar.update();
    bar.focus_chatfield();
    const auto lines = bar.lines.size();
    const auto submit = [&](const std::string& text) {
        bar.chatfield.add_string(text);
        bar.chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
    };

    bar.set_chat_target(UIChatbar::CHT_BUDDY);
    submit("hi buddies");
    REQUIRE(said.size() == 1);
    CHECK(said[0] == std::make_pair(std::string("hi buddies"), kitty_game_v1_ChatChannel_CHAT_CHANNEL_BUDDY));
    CHECK(bar.lines.size() == lines);

    // Blank text sends nothing; other tabs keep their channels.
    submit("   ");
    CHECK(said.size() == 1);
    bar.set_chat_target(UIChatbar::CHT_PARTY);
    submit("hi party");
    REQUIRE(said.size() == 2);
    CHECK(said[1].second == kitty_game_v1_ChatChannel_CHAT_CHANNEL_PARTY);
    CHECK(commands.empty());
}
