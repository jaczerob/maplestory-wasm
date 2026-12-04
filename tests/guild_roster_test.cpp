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
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests mark the typed field active, swap the UI state and read the invitation dialog.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIGuild.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Guild.h"
#include "client/Net/SocialState.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Util/Misc.h"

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
        int32_t id = 0, rank = 0;
        bool accept = false;
        bool operator==(const Command& o) const
        {
            return body == o.body && name == o.name && id == o.id && rank == o.rank && accept == o.accept;
        }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, kitty_game_v1_ChatChannel>> said;
    std::vector<std::pair<std::string, UIChatbar::LineType>> status_lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;
    bool statusbar_present = false;

    constexpr pb_size_t CREATE = kitty_game_v1_ClientEnvelope_create_guild_tag;
    constexpr pb_size_t INVITE = kitty_game_v1_ClientEnvelope_invite_to_guild_tag;
    constexpr pb_size_t ANSWER = kitty_game_v1_ClientEnvelope_answer_guild_invite_tag;
    constexpr pb_size_t LEAVE = kitty_game_v1_ClientEnvelope_leave_guild_tag;
    constexpr pb_size_t EXPEL = kitty_game_v1_ClientEnvelope_expel_guild_member_tag;
    constexpr pb_size_t RANK = kitty_game_v1_ClientEnvelope_change_guild_member_rank_tag;
    constexpr auto ACCEPTED = kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ACCEPTED;

    // Keeps the elements it is given so the guild window and dialog open for real; the status bar is an inert
    // stand-in whose send_chatline the test records.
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

// TypedField's socket, chat and party sends: the guild seam's real envelope builders run against them.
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
        case CREATE: sent.name = cmd.body.create_guild.name; break;
        case INVITE: sent.name = cmd.body.invite_to_guild.name; break;
        case ANSWER:
            sent.id = cmd.body.answer_guild_invite.guild_id;
            sent.accept = cmd.body.answer_guild_invite.accept;
            break;
        case EXPEL: sent.id = cmd.body.expel_guild_member.character_id; break;
        case RANK:
            sent.id = cmd.body.change_guild_member_rank.character_id;
            sent.rank = cmd.body.change_guild_member_rank.rank;
            break;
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
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    // The ranking board compiles PanelList, whose mesos labels only need digit grouping.
    void string_format::split_number(std::string&) {}
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    bool AutoBattle::command(const std::string&) { return false; }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    bool Stage::toggle_autobattle() { return false; }
    void UIStatusMessenger::show_party_invite(int32_t, const std::string&) {}
    void UIStatusMessenger::clear_party_invite() {}
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType type) { status_lines.emplace_back(line, type); }
}

namespace
{
    struct MemberSpec { int32_t id; const char* name; int32_t level, rank; bool online; int32_t channel; };

    constexpr int32_t LEADER = 7, JUNIOR = 8, SECOND_JUNIOR = 9, MEMBER = 21, NEWBIE = 30;
    const std::vector<MemberSpec> ROSTER{{LEADER, "Player", 10, 1, true, 1}, {JUNIOR, "Friend", 30, 2, true, 2},
        {SECOND_JUNIOR, "Helper", 25, 2, false, 0}, {MEMBER, "Away", 31, 3, false, 0}, {NEWBIE, "Newbie", 12, 5, true, 1}};

    // Applies a guild section built from temporaries, so the model must keep its own copy. Rank is the viewer's.
    bool apply_guild(int32_t rank, const std::vector<MemberSpec>& members = ROSTER, const char* notice = "Welcome",
        int32_t capacity = 10)
    {
        std::vector<kitty_game_v1_GuildMember> list;
        for (const auto& m : members)
            list.push_back({m.id, const_cast<char*>(m.name), m.level, 100, m.rank, m.online, m.channel});
        std::array<char*, 5> titles{const_cast<char*>("Master"), const_cast<char*>("Jr. Master"),
            const_cast<char*>("Member"), const_cast<char*>("Member"), const_cast<char*>("Recruit")};
        kitty_game_v1_OwnerSocial social{};
        social.has_guild = true;
        social.guild.has_guild = true;
        auto& g = social.guild.guild;
        g.guild_id = 4;
        g.name = const_cast<char*>("Kitties");
        g.leader_id = LEADER;
        g.rank = rank;
        g.rank_titles_count = titles.size();
        g.rank_titles = titles.data();
        g.capacity = capacity;
        g.notice = const_cast<char*>(notice);
        g.members_count = static_cast<pb_size_t>(list.size());
        g.members = list.data();
        return SocialState::get().apply(social);
    }

    // Replaces the guild section with only an invitation, or with nothing.
    bool apply_invite(int32_t guild_id, const char* guild_name = "Kitties", int32_t inviter = LEADER,
        const char* inviter_name = "Player")
    {
        kitty_game_v1_OwnerSocial social{};
        social.has_guild = true;
        social.guild.has_invite = guild_id != 0;
        social.guild.invite = {guild_id, const_cast<char*>(guild_name), inviter, const_cast<char*>(inviter_name)};
        return SocialState::get().apply(social);
    }

    bool clear_guild() { return apply_invite(0); }

    kitty_game_v1_GuildState state(int32_t rank)
    {
        kitty_game_v1_GuildState g{};
        g.leader_id = LEADER;
        g.rank = rank;
        return g;
    }

    kitty_game_v1_GuildMember person(int32_t id, int32_t rank) { return {id, nullptr, 1, 0, rank, true, 1}; }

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

    class ProbeGuild : public UIGuild
    {
    public:
        static constexpr uint16_t CREATE_BUTTON = BT_CREATE, INVITE_BUTTON = BT_INVITE, LEAVE_BUTTON = BT_LEAVE,
            ACCEPT_BUTTON = BT_ACCEPT, DECLINE_BUTTON = BT_DECLINE, PROMOTE_BUTTON = BT_PROMOTE,
            DEMOTE_BUTTON = BT_DEMOTE, EXPEL_BUTTON = BT_EXPEL;
        static constexpr uint16_t CARD_ACTIONS[] = {BT_ACCEPT, BT_DECLINE, BT_PROMOTE, BT_DEMOTE, BT_EXPEL};

        using UIGuild::button_pressed;
        using UIGuild::capacity;
        using UIGuild::content;
        using UIGuild::field_rect;
        using UIGuild::first_row;
        using UIGuild::in_guild;
        using UIGuild::row_rect;
        using UIGuild::rows;
        using UIGuild::selected_row;
        using UIGuild::status;
        using UIGuild::type;
        using UIGuild::visible_rows;

        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        // The card actions currently shown.
        std::set<uint16_t> actions() const
        {
            std::set<uint16_t> ids;
            for (const auto id : CARD_ACTIONS)
                if (shown(id)) ids.insert(id);
            return ids;
        }

        void tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            send_cursor(true, at);
            send_cursor(false, at);
        }
        void press(uint16_t id) { tap(center(area(id))); }
        void select(size_t slot) { tap(center(row_rect(slot))); }
        // Selects the card of a character.
        void pick(int32_t id)
        {
            const auto& list = rows();
            const auto it = std::find_if(list.begin(), list.end(), [id](const Row& row) { return row.id == id; });
            REQUIRE(it != list.end());
            select_row(static_cast<int>(it - list.begin()));
        }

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
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            said.clear();
            status_lines.clear();
            next_sequence = 1;
            connected = true;
            statusbar_present = false;
            auto& field = TypedField::get();
            field.active_ = true;
            field.guild_.clear();
            field.guild_invite_ = {};
            viewport(640, 360);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    using Actions = std::set<uint16_t>;
}

TEST_CASE("The social model keeps its own copy of the guild section and replaces it when present")
{
    Fixture fixture;
    const auto before = SocialState::get().revision();
    REQUIRE(apply_guild(1));
    CHECK(SocialState::get().revision() > before);
    const auto& owner = SocialState::get().guild();
    REQUIRE(owner.has_guild);
    CHECK_FALSE(owner.has_invite);
    CHECK(std::string(owner.guild.name) == "Kitties");
    CHECK(std::string(owner.guild.notice) == "Welcome");
    REQUIRE(owner.guild.rank_titles_count == 5);
    CHECK(std::string(owner.guild.rank_titles[1]) == "Jr. Master");
    REQUIRE(owner.guild.members_count == ROSTER.size());
    CHECK(std::string(owner.guild.members[1].name) == "Friend");
    CHECK(owner.guild.members[1].channel_id == 2);

    // A change without the guild keeps it; an invitation-only section replaces it.
    kitty_game_v1_OwnerSocial other{};
    other.has_marriage = true;
    REQUIRE(SocialState::get().apply(other));
    CHECK(SocialState::get().guild().has_guild);
    REQUIRE(apply_invite(5, "Dogs", 40, "Barker"));
    CHECK_FALSE(SocialState::get().guild().has_guild);
    REQUIRE(SocialState::get().guild().has_invite);
    CHECK(std::string(SocialState::get().guild().invite.guild_name) == "Dogs");
    REQUIRE(clear_guild());
    CHECK_FALSE(SocialState::get().guild().has_invite);

    // Invalid UTF-8 fails the copy and keeps the previous section.
    REQUIRE(apply_guild(1));
    REQUIRE_FALSE(apply_guild(1, {{LEADER, "\xff\xfe", 10, 1, true, 1}}));
    CHECK(SocialState::get().guild().guild.members_count == ROSTER.size());
}

TEST_CASE("Invite needs the leader or a jr. master; everyone but the leader may leave")
{
    for (int32_t rank = 1; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        CHECK(guild::may_invite(state(rank)) == (rank <= 2));
        CHECK(guild::may_leave(state(rank)) == (rank > 1));
    }
}

TEST_CASE("The leader expels anyone else; a jr. master only ranks 3-5; other ranks no one")
{
    const auto leader = state(1), junior = state(2);
    CHECK_FALSE(guild::may_expel(leader, person(LEADER, 1)));
    for (int32_t rank = 2; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        CHECK(guild::may_expel(leader, person(MEMBER, rank)));
        CHECK(guild::may_expel(junior, person(MEMBER, rank)) == (rank > 2));
    }
    CHECK_FALSE(guild::may_expel(junior, person(LEADER, 1)));
    for (int32_t viewer = 3; viewer <= 5; ++viewer)
        for (int32_t rank = 1; rank <= 5; ++rank)
        {
            CAPTURE(viewer);
            CAPTURE(rank);
            CHECK_FALSE(guild::may_expel(state(viewer), person(MEMBER, rank)));
        }
}

TEST_CASE("The leader sets ranks 2-5; a jr. master moves ranks 3-5 among 3-5; an unchanged rank is no change")
{
    const auto leader = state(1), junior = state(2), member = state(3);
    for (int32_t from = 2; from <= 5; ++from)
        for (int32_t to = 0; to <= 6; ++to)
        {
            CAPTURE(from);
            CAPTURE(to);
            const bool moves = to != from && to >= 2 && to <= 5;
            CHECK(guild::may_set_rank(leader, person(MEMBER, from), to) == moves);
            CHECK(guild::may_set_rank(junior, person(MEMBER, from), to) == (moves && from > 2 && to > 2));
            CHECK_FALSE(guild::may_set_rank(member, person(NEWBIE, from), to));
        }
    for (int32_t to = 2; to <= 5; ++to)
    {
        CHECK_FALSE(guild::may_set_rank(leader, person(LEADER, 1), to));
        CHECK_FALSE(guild::may_set_rank(junior, person(LEADER, 1), to));
    }
}

TEST_CASE("Rank titles come from the guild, falling back to the rank number")
{
    Fixture fixture;
    REQUIRE(apply_guild(1));
    const auto& g = SocialState::get().guild().guild;
    CHECK(guild::rank_title(g, 1) == "Master");
    CHECK(guild::rank_title(g, 5) == "Recruit");
    CHECK(guild::rank_title(g, 0) == "Rank 0");
    CHECK(guild::rank_title(g, 6) == "Rank 6");
    CHECK(guild::rank_title(state(3), 3) == "Rank 3");
    char empty[] = "";
    char* titles[] = {empty};
    auto partial = state(1);
    partial.rank_titles_count = 1;
    partial.rank_titles = titles;
    CHECK(guild::rank_title(partial, 1) == "Rank 1");
}

TEST_CASE("Guild commands send the F22 envelopes and return their sequence")
{
    Fixture fixture;
    REQUIRE(apply_guild(1));
    CHECK(guild::create("Kitties") == 1);
    CHECK(guild::invite("Friend") == 2);
    CHECK(guild::answer(4, true) == 3);
    CHECK(guild::answer(4, false) == 4);
    CHECK(guild::leave() == 5);
    CHECK(guild::expel(MEMBER) == 6);
    CHECK(guild::set_rank(JUNIOR, 3) == 7);
    const std::vector<Command> expected{{CREATE, "Kitties"}, {INVITE, "Friend"}, {ANSWER, {}, 4, 0, true},
        {ANSWER, {}, 4, 0, false}, {LEAVE}, {EXPEL, {}, MEMBER}, {RANK, {}, JUNIOR, 3}};
    CHECK(commands == expected);
    const auto& pending = TypedField::get().guild_;
    REQUIRE(pending.size() == 7);
    CHECK(pending.at(1).accepted == "Founded the guild Kitties.");
    CHECK(pending.at(2).accepted == "Invited Friend to the guild.");
    CHECK(pending.at(4).accepted == "Declined the guild invitation.");
    CHECK(pending.at(5).accepted == "You left the guild.");
    CHECK(pending.at(6).accepted == "Expelled Away from the guild.");
    CHECK(pending.at(7).accepted == "Friend is now Member.");
}

TEST_CASE("Accepting names the invited guild; unknown members and guilds read generically")
{
    Fixture fixture;
    REQUIRE(apply_invite(5, "Dogs"));
    guild::answer(5, true);
    guild::answer(6, true);
    guild::expel(99);
    guild::set_rank(99, 4);
    const auto& pending = TypedField::get().guild_;
    CHECK(pending.at(1).accepted == "You joined Dogs.");
    CHECK(pending.at(2).accepted == "You joined the guild.");
    CHECK(pending.at(3).accepted == "Expelled That member from the guild.");
    CHECK(pending.at(4).accepted == "That member is now Rank 4.");
}

TEST_CASE("Guild commands outside the wire shape or the field send nothing")
{
    Fixture fixture;
    CHECK(guild::create("") == 0);
    CHECK(guild::create("FourteenChars!") == 0);
    CHECK(guild::invite("") == 0);
    CHECK(guild::invite("FourteenChars!") == 0);
    CHECK(guild::answer(0, true) == 0);
    CHECK(guild::answer(-1, false) == 0);
    CHECK(guild::expel(0) == 0);
    CHECK(guild::expel(-3) == 0);
    CHECK(guild::set_rank(0, 3) == 0);
    CHECK(guild::set_rank(JUNIOR, 1) == 0);
    CHECK(guild::set_rank(JUNIOR, 6) == 0);
    CHECK(commands.empty());

    // Bounds: 1- and 13-byte names, ranks 2 and 5.
    CHECK(guild::create("ThirteenChars") != 0);
    CHECK(guild::invite("A") != 0);
    CHECK(guild::set_rank(JUNIOR, 2) != 0);
    CHECK(guild::set_rank(JUNIOR, 5) != 0);
    CHECK(commands.size() == 4);

    TypedField::get().active_ = false;
    CHECK(guild::create("Kitties") == 0);
    CHECK(guild::leave() == 0);
    CHECK(commands.size() == 4);

    // A refused send records no pending command.
    TypedField::get().active_ = true;
    connected = false;
    CHECK(guild::leave() == 0);
    CHECK(TypedField::get().guild_.size() == 4);
}

TEST_CASE("Results reach the window and the status line once, red for a refusal; unknown replies are ignored")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_guild(1));
    auto window = UI::get().emplace<UIGuild>();
    REQUIRE(window);
    auto& probe = static_cast<ProbeGuild&>(*window);

    const auto invite = guild::invite("Friend");
    CHECK(probe.status() == "3 online");
    TypedField::get().guild_result(invite + 1, ACCEPTED);
    CHECK(status_lines.empty());
    TypedField::get().guild_result(invite, ACCEPTED);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("Invited Friend to the guild."), UIChatbar::WHITE));
    CHECK(probe.status() == "Invited Friend to the guild.");
    TypedField::get().guild_result(invite, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_GUILD_FULL);
    CHECK(status_lines.size() == 1);

    const auto expel = guild::expel(MEMBER);
    TypedField::get().guild_result(expel, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_PERMITTED);
    REQUIRE(status_lines.size() == 2);
    CHECK(status_lines[1] == std::make_pair(std::string("Your guild rank does not allow that."), UIChatbar::RED));
    CHECK(probe.status() == "Your guild rank does not allow that.");
    CHECK(TypedField::get().guild_.empty());

    // Without the window or the status bar the reply still settles the command.
    ui_state().elements[UIElement::GUILD].reset();
    statusbar_present = false;
    const auto leave = guild::leave();
    TypedField::get().guild_result(leave, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_UNAVAILABLE);
    CHECK(TypedField::get().guild_.empty());
    CHECK(status_lines.size() == 2);
}

TEST_CASE("A new invitation asks once: Join accepts, Decline and Escape decline")
{
    Fixture fixture;
    auto& field = TypedField::get();
    REQUIRE(apply_invite(4, "Kitties", LEADER, "Player"));
    field.guild_invited(true);
    auto dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Player invited you to join the guild Kitties.");
    dialog->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ANSWER, {}, 4, 0, true});
    CHECK(field.guild_.at(1).accepted == "You joined Kitties.");

    // The same invitation again does not ask; another inviter does.
    ui_state().elements[UIElement::NOTICE].reset();
    field.guild_invited(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(4, "Kitties", JUNIOR, "Friend"));
    field.guild_invited(true);
    dialog = UI::get().get_element<UIYesNo>();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Friend invited you to join the guild Kitties.");
    dialog->send_key(0, true, true);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{ANSWER, {}, 4, 0, false});

    // A cleared invitation forgets it, so the same one asks again; a nameless inviter reads as someone.
    ui_state().elements[UIElement::NOTICE].reset();
    REQUIRE(clear_guild());
    field.guild_invited(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(4, "Kitties", JUNIOR, ""));
    field.guild_invited(true);
    REQUIRE(UI::get().get_element<UIYesNo>());
    CHECK(UI::get().get_element<UIYesNo>()->message_text == "Someone invited you to join the guild Kitties.");
}

TEST_CASE("A snapshot records its pending invitation without asking")
{
    Fixture fixture;
    auto& field = TypedField::get();
    REQUIRE(apply_invite(4));
    field.guild_invited(false);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    field.guild_invited(true);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    REQUIRE(apply_invite(5, "Dogs"));
    field.guild_invited(true);
    CHECK(UI::get().get_element<UIYesNo>());
    CHECK(commands.empty());
}

TEST_CASE("Outside a guild the window offers Create and says so")
{
    Fixture fixture;
    ProbeGuild panel;
    CHECK_FALSE(panel.in_guild());
    CHECK(panel.rows().empty());
    CHECK(panel.capacity().empty());
    CHECK(panel.status().empty());
    CHECK(panel.drew("You are not in a guild."));
    CHECK(panel.drew("Guild name"));
    CHECK(panel.shown(ProbeGuild::CREATE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeGuild::INVITE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeGuild::LEAVE_BUTTON));
    CHECK(panel.actions().empty());
    panel.select(0);
    CHECK(panel.selected_row() == -1);
}

TEST_CASE("Create sends the trimmed name and clears it; an empty name sends nothing")
{
    Fixture fixture;
    ProbeGuild panel;
    panel.press(ProbeGuild::CREATE_BUTTON);
    CHECK(commands.empty());
    CHECK(panel.status() == "Enter a guild name.");

    panel.type("  Kitties ");
    panel.press(ProbeGuild::CREATE_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{CREATE, "Kitties"});
    CHECK(panel.status() == "Sending...");
    panel.press(ProbeGuild::CREATE_BUTTON);
    CHECK(commands.size() == 1);

    panel.result("That guild name is taken.", true);
    CHECK(panel.status() == "That guild name is taken.");
    CHECK(panel.drew("That guild name is taken."));
}

TEST_CASE("A pending invitation shows as a card with Accept and Decline")
{
    Fixture fixture;
    REQUIRE(apply_invite(4, "Kitties", LEADER, "Player"));
    ProbeGuild panel;
    REQUIRE(panel.rows().size() == 1);
    CHECK(panel.rows()[0].invite);
    CHECK(panel.rows()[0].name == "Kitties");
    CHECK(panel.drew("Invited by Player"));
    CHECK(panel.shown(ProbeGuild::CREATE_BUTTON));
    CHECK(panel.actions().empty());

    panel.select(0);
    CHECK(panel.actions() == Actions{ProbeGuild::ACCEPT_BUTTON, ProbeGuild::DECLINE_BUTTON});
    CHECK(inside(panel.row_rect(0), panel.area(ProbeGuild::ACCEPT_BUTTON)));
    panel.press(ProbeGuild::DECLINE_BUTTON);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ANSWER, {}, 4, 0, false});
    panel.press(ProbeGuild::ACCEPT_BUTTON);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{ANSWER, {}, 4, 0, true});
}

TEST_CASE("A member sees the name, notice, capacity and each member's rank title, level and channel")
{
    Fixture fixture;
    REQUIRE(apply_guild(3));
    viewport(1280, 720);
    ProbeGuild panel;
    CHECK(panel.in_guild());
    REQUIRE(panel.rows().size() == ROSTER.size());
    CHECK(panel.rows()[0].name == "Player");
    CHECK(panel.rows()[0].detail == "Master - Lv. 10 - Channel 1");
    CHECK(panel.rows()[1].detail == "Jr. Master - Lv. 30 - Channel 2");
    CHECK(panel.rows()[3].detail == "Member - Lv. 31 - Offline");
    CHECK(panel.rows()[4].detail == "Recruit - Lv. 12 - Channel 1");
    CHECK(panel.capacity() == "5 / 10");
    CHECK(panel.status() == "3 online");
    panel.update();
    CHECK(panel.drew("Kitties"));
    CHECK(panel.drew("Welcome"));
    CHECK(panel.drew("5 / 10"));
    CHECK(panel.drew("Member - Lv. 31 - Offline"));

    REQUIRE(apply_guild(3, ROSTER, ""));
    panel.update();
    CHECK(panel.drew("No notice."));
}

TEST_CASE("The leader invites, cannot leave, and promotes, demotes and expels everyone else within ranks 2-5")
{
    Fixture fixture;
    REQUIRE(apply_guild(1));
    viewport(1280, 720);
    ProbeGuild panel;
    CHECK(panel.shown(ProbeGuild::INVITE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeGuild::LEAVE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeGuild::CREATE_BUTTON));
    CHECK(panel.drew("Character name"));

    panel.pick(LEADER);
    CHECK(panel.actions().empty());
    panel.pick(JUNIOR);
    CHECK(panel.actions() == Actions{ProbeGuild::DEMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});
    panel.pick(MEMBER);
    CHECK(panel.actions() == Actions{ProbeGuild::PROMOTE_BUTTON, ProbeGuild::DEMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});
    panel.pick(NEWBIE);
    CHECK(panel.actions() == Actions{ProbeGuild::PROMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});

    panel.pick(MEMBER);
    panel.press(ProbeGuild::PROMOTE_BUTTON);
    panel.press(ProbeGuild::DEMOTE_BUTTON);
    panel.press(ProbeGuild::EXPEL_BUTTON);
    panel.type("Recruit");
    panel.press(ProbeGuild::INVITE_BUTTON);
    const std::vector<Command> expected{{RANK, {}, MEMBER, 2}, {RANK, {}, MEMBER, 4}, {EXPEL, {}, MEMBER},
        {INVITE, "Recruit"}};
    CHECK(commands == expected);
    CHECK(TypedField::get().guild_.at(1).accepted == "Away is now Jr. Master.");
}

TEST_CASE("A jr. master invites, leaves, and acts only on ranks 3-5 within ranks 3-5")
{
    Fixture fixture;
    REQUIRE(apply_guild(2));
    viewport(1280, 720);
    ProbeGuild panel;
    CHECK(panel.shown(ProbeGuild::INVITE_BUTTON));
    CHECK(panel.shown(ProbeGuild::LEAVE_BUTTON));

    for (const auto id : {LEADER, JUNIOR, SECOND_JUNIOR})
    {
        CAPTURE(id);
        panel.pick(id);
        CHECK(panel.actions().empty());
    }
    panel.pick(MEMBER);
    CHECK(panel.actions() == Actions{ProbeGuild::DEMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});
    panel.pick(NEWBIE);
    CHECK(panel.actions() == Actions{ProbeGuild::PROMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});
    panel.press(ProbeGuild::PROMOTE_BUTTON);
    panel.press(ProbeGuild::LEAVE_BUTTON);
    const std::vector<Command> expected{{RANK, {}, NEWBIE, 4}, {LEAVE}};
    CHECK(commands == expected);
}

TEST_CASE("Ranks 3-5 only leave: no invite field and no card actions")
{
    Fixture fixture;
    for (int32_t rank = 3; rank <= 5; ++rank)
    {
        CAPTURE(rank);
        REQUIRE(apply_guild(rank));
        ProbeGuild panel;
        CHECK_FALSE(panel.shown(ProbeGuild::INVITE_BUTTON));
        CHECK_FALSE(panel.shown(ProbeGuild::CREATE_BUTTON));
        CHECK(panel.shown(ProbeGuild::LEAVE_BUTTON));
        CHECK_FALSE(panel.drew("Character name"));
        for (size_t slot = 0; slot < panel.visible_rows() && slot < panel.rows().size(); ++slot)
        {
            panel.select(slot);
            CHECK(panel.actions().empty());
        }
        // Return with typed text sends nothing without the field.
        panel.type("Someone");
        panel.send_key(KeyAction::RETURN, true, false);
        CHECK(commands.empty());
    }
}

TEST_CASE("Hidden actions send nothing even when pressed directly")
{
    Fixture fixture;
    REQUIRE(apply_guild(3));
    ProbeGuild panel;
    panel.pick(NEWBIE);
    for (const auto id : {ProbeGuild::PROMOTE_BUTTON, ProbeGuild::DEMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON,
             ProbeGuild::ACCEPT_BUTTON, ProbeGuild::DECLINE_BUTTON, ProbeGuild::INVITE_BUTTON})
        panel.button_pressed(id);
    CHECK(commands.empty());

    REQUIRE(apply_guild(1));
    panel.update();
    panel.pick(LEADER);
    panel.button_pressed(ProbeGuild::EXPEL_BUTTON);
    panel.button_pressed(ProbeGuild::LEAVE_BUTTON);
    CHECK(commands.empty());
}

TEST_CASE("Invite sends the trimmed name; an empty name and an unsent command say so")
{
    Fixture fixture;
    REQUIRE(apply_guild(2));
    ProbeGuild panel;
    panel.press(ProbeGuild::INVITE_BUTTON);
    CHECK(commands.empty());
    CHECK(panel.status() == "Enter a character name to invite.");

    panel.type(" Recruit ");
    panel.send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{INVITE, "Recruit"});

    connected = false;
    panel.type("Other");
    panel.press(ProbeGuild::INVITE_BUTTON);
    CHECK(panel.status() == "The guild command could not be sent.");
    CHECK(TypedField::get().guild_.size() == 1);

    // An inactive field sends nothing at all.
    TypedField::get().active_ = false;
    connected = true;
    panel.press(ProbeGuild::LEAVE_BUTTON);
    CHECK(commands.size() == 2);
    CHECK(panel.status() == "The guild command could not be sent.");
}

TEST_CASE("Roster changes refresh on update, keep the selected member and switch between guild and none")
{
    Fixture fixture;
    REQUIRE(apply_guild(1));
    viewport(1280, 720);
    ProbeGuild panel;
    REQUIRE(panel.visible_rows() >= ROSTER.size());
    panel.pick(MEMBER);
    REQUIRE(panel.selected_row() == 3);

    // Helper left: Away moves up and stays selected with its actions; presence follows.
    REQUIRE(apply_guild(1, {{LEADER, "Player", 10, 1, true, 1}, {JUNIOR, "Friend", 30, 2, false, 0},
        {MEMBER, "Away", 31, 3, true, 3}}));
    panel.update();
    REQUIRE(panel.rows().size() == 3);
    CHECK(panel.selected_row() == 2);
    CHECK(panel.rows()[2].detail == "Member - Lv. 31 - Channel 3");
    CHECK(panel.actions() == Actions{ProbeGuild::PROMOTE_BUTTON, ProbeGuild::DEMOTE_BUTTON, ProbeGuild::EXPEL_BUTTON});
    CHECK(panel.capacity() == "3 / 10");
    CHECK(panel.status() == "2 online");

    // The selected member is expelled: the selection and its actions clear.
    REQUIRE(apply_guild(1, {{LEADER, "Player", 10, 1, true, 1}}));
    panel.update();
    CHECK(panel.selected_row() == -1);
    CHECK(panel.actions().empty());

    // Leaving the guild returns to Create and clears the typed name.
    panel.type("Half typed");
    REQUIRE(clear_guild());
    panel.update();
    CHECK_FALSE(panel.in_guild());
    CHECK(panel.rows().empty());
    CHECK(panel.shown(ProbeGuild::CREATE_BUTTON));
    CHECK_FALSE(panel.shown(ProbeGuild::INVITE_BUTTON));
    CHECK(panel.capacity().empty());
    panel.press(ProbeGuild::CREATE_BUTTON);
    CHECK(commands.empty());

    // A command reply outlasts the change that follows it.
    panel.result("You joined Kitties.", false);
    REQUIRE(apply_guild(5));
    panel.update();
    CHECK(panel.in_guild());
    CHECK(panel.status() == "You joined Kitties.");
}

TEST_CASE("Cards, the field and the footer buttons fit the content as 44 px targets at desktop and phone sizes")
{
    Fixture fixture;
    static const std::vector<std::string> names = [] {
        std::vector<std::string> list;
        for (int i = 0; i < 30; ++i) list.push_back("Member" + std::to_string(i));
        return list;
    }();
    // The first card is a rank 3 member, so it has every action the viewer may take.
    std::vector<MemberSpec> many;
    for (int i = 0; i < 30; ++i) many.push_back({100 + i, names[i].c_str(), 20 + i, 3 + i % 3, i % 2 == 0, 1});
    many.push_back({LEADER, "Player", 10, 1, true, 1});
    for (const int32_t rank : {1, 2, 4})
        for (const auto& view : VIEWS)
        {
            CAPTURE(rank);
            CAPTURE(view.width);
            REQUIRE(apply_guild(rank, many, "Welcome", 50));
            viewport(view.width, view.height, view.touch);
            ProbeGuild panel;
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
            CHECK(panel.row_rect(panel.visible_rows() - 1).b() < panel.field_rect().t());
            std::vector<Rectangle<int16_t>> footer;
            if (rank <= 2) footer.push_back(panel.field_rect());
            for (const auto id : {ProbeGuild::INVITE_BUTTON, ProbeGuild::LEAVE_BUTTON})
                if (panel.shown(id)) footer.push_back(panel.area(id));
            CHECK(footer.size() == (rank == 1 ? 2u : rank == 2 ? 3u : 1u));
            for (size_t i = 0; i < footer.size(); ++i)
            {
                CHECK(inside(content, footer[i]));
                CHECK(footer[i].height() >= target);
                CHECK(footer[i].width() >= target);
                if (i) CHECK(footer[i].l() > footer[i - 1].r());
            }

            // A member of rank 3 shows every action the viewer has, as 44 px targets on the card.
            panel.select(0);
            for (const auto id : panel.actions())
            {
                CHECK(panel.area(id).height() >= target);
                CHECK(inside(panel.row_rect(0), panel.area(id)));
            }
            if (rank <= 2) CHECK_FALSE(panel.actions().empty());

            // The wheel scrolls to the last card and no further.
            for (int i = 0; i < 40; ++i) panel.send_scroll(-1);
            CHECK(panel.first_row() + panel.visible_rows() == panel.rows().size());
            CHECK(panel.actions().empty());
            for (int i = 0; i < 40; ++i) panel.send_scroll(1);
            CHECK(panel.first_row() == 0);
        }
}

TEST_CASE("Every refusal reason has its own text; unknown outcomes read as rejected")
{
    const kitty_game_v1_GuildOutcome outcomes[] = {kitty_game_v1_GuildOutcome_GUILD_OUTCOME_REJECTED,
        kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_IN_GUILD, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ALREADY_IN_GUILD,
        kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_PERMITTED, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_TARGET_NOT_FOUND,
        kitty_game_v1_GuildOutcome_GUILD_OUTCOME_GUILD_FULL, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NAME_TAKEN,
        kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NAME_INVALID, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_INVITE_NOT_FOUND,
        kitty_game_v1_GuildOutcome_GUILD_OUTCOME_CAPACITY_MAXED, kitty_game_v1_GuildOutcome_GUILD_OUTCOME_UNAVAILABLE};
    std::set<std::string> texts;
    for (const auto outcome : outcomes) texts.insert(guild::refusal_text(outcome));
    CHECK(texts.size() == std::size(outcomes));
    const auto rejected = guild::refusal_text(kitty_game_v1_GuildOutcome_GUILD_OUTCOME_REJECTED);
    CHECK(guild::refusal_text(kitty_game_v1_GuildOutcome_GUILD_OUTCOME_UNSPECIFIED) == rejected);
    CHECK(guild::refusal_text(static_cast<kitty_game_v1_GuildOutcome>(99)) == rejected);
    CHECK(guild::refusal_text(kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NAME_INVALID) == "Guild names are 4 to 13 characters.");
}

TEST_CASE("The chat bar's Guild tab sends typed guild chat and relies on the server echo")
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

    bar.set_chat_target(UIChatbar::CHT_GUILD);
    submit("hi guild");
    REQUIRE(said.size() == 1);
    CHECK(said[0] == std::make_pair(std::string("hi guild"), kitty_game_v1_ChatChannel_CHAT_CHANNEL_GUILD));
    CHECK(bar.lines.size() == lines);
    submit("   ");
    CHECK(said.size() == 1);
    CHECK(commands.empty());
}
