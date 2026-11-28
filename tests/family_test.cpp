#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests mark the typed field active, swap the UI state and drive the dialogs.
#define private public
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIIcons.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIFamily.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Family.h"
#include "client/Net/SocialState.h"
#include "client/Net/TypedField.h"
#undef private

using namespace jrc;
using family::Relation;
using game::SocialState;
using game::TypedField;

namespace
{
    // One sent command, with its strings copied before the caller's buffers go away.
    struct Command
    {
        pb_size_t body;
        std::string text;
        int32_t senior = 0;
        bool accept = false;
        bool operator==(const Command& o) const
        {
            return body == o.body && text == o.text && senior == o.senior && accept == o.accept;
        }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, UIChatbar::LineType>> status_lines;
    uint64_t next_sequence = 1;
    // False makes the session refuse every send, as a closed socket does.
    bool connected = true;
    bool statusbar_present = false;

    constexpr pb_size_t CREATE = kitty_game_v1_ClientEnvelope_create_family_tag;
    constexpr pb_size_t INVITE = kitty_game_v1_ClientEnvelope_invite_family_junior_tag;
    constexpr pb_size_t ANSWER = kitty_game_v1_ClientEnvelope_answer_family_invite_tag;
    constexpr pb_size_t LEAVE = kitty_game_v1_ClientEnvelope_leave_family_tag;
    constexpr pb_size_t PRECEPTS = kitty_game_v1_ClientEnvelope_set_family_precepts_tag;
    constexpr auto ACCEPTED = kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_ACCEPTED;
    constexpr auto REJECTED = kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_REJECTED;
    constexpr auto UNAVAILABLE = kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_UNAVAILABLE;

    // Keeps the elements it is given so the window and dialogs open for real; the status bar is an inert stand-in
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

// TypedField's socket: the family seam's real envelope builders run against it.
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
        case INVITE: sent.text = cmd.body.invite_family_junior.name; break;
        case PRECEPTS: sent.text = cmd.body.set_family_precepts.precepts; break;
        case ANSWER:
            sent.senior = cmd.body.answer_family_invite.senior_id;
            sent.accept = cmd.body.answer_family_invite.accept;
            break;
        default: break;
        }
        commands.push_back(sent);
        return connected ? next_sequence++ : 0;
    }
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
    struct MemberSpec
    {
        int32_t id;
        const char* name;
        int32_t senior;
        bool online = true;
    };

    constexpr int32_t LEADER = 1, GRAND = 2, SENIOR = 3, COUSIN = 4, OWNER = 7, FRIEND = 8, SECOND = 9, KID = 10,
        KID2 = 11;
    // The owner's full pedigree in the server's chart order.
    const std::vector<MemberSpec> CHART{{LEADER, "Leader", 0}, {GRAND, "Grand", LEADER}, {SENIOR, "Senior", GRAND},
        {OWNER, "Player", SENIOR}, {COUSIN, "Cousin", SENIOR}, {FRIEND, "Friend", OWNER}, {KID, "Kid", FRIEND},
        {SECOND, "Second", OWNER, false}, {KID2, "Kid2", SECOND}};
    // The owner leads, with one junior.
    const std::vector<MemberSpec> LED{{OWNER, "Player", 0}, {FRIEND, "Friend", OWNER}};

    // A family section built from temporaries, so the model must keep its own copy.
    struct Section
    {
        std::vector<MemberSpec> members;
        int32_t leader = LEADER;
        const char* precepts = "Be kind";
        int32_t invite = 0;
        const char* inviter = "Friend";
        int32_t total = 0, generations = 5;
    };

    bool apply(const Section& section)
    {
        std::vector<kitty_game_v1_FamilyMember> list;
        for (const auto& m : section.members)
        {
            kitty_game_v1_FamilyMember member{};
            member.character_id = m.id;
            member.name = const_cast<char*>(m.name);
            member.level = 20 + m.id;
            member.senior_id = m.senior;
            member.reputation = m.id * 10;
            member.total_reputation = m.id * 100;
            member.today_reputation = m.id;
            member.online = m.online;
            member.channel_id = m.online ? 1 : 0;
            list.push_back(member);
        }
        kitty_game_v1_OwnerSocial social{};
        social.has_family = true;
        auto& owner = social.family;
        owner.has_family = !list.empty();
        owner.family.family_id = 3;
        owner.family.name = const_cast<char*>("Leader");
        owner.family.leader_id = section.leader;
        owner.family.precepts = const_cast<char*>(section.precepts);
        owner.family.total_members = section.total ? section.total : static_cast<int32_t>(list.size());
        owner.family.total_generations = section.generations;
        owner.family.members_count = static_cast<pb_size_t>(list.size());
        owner.family.members = list.data();
        owner.has_invite = section.invite != 0;
        owner.invite = {section.invite, const_cast<char*>(section.inviter)};
        return SocialState::get().apply(social);
    }

    bool apply_chart() { return apply({CHART}); }
    bool apply_invite(int32_t senior, const char* name = "Friend") { return apply({{}, 0, "", senior, name}); }
    bool clear_family() { return apply({{}, 0, ""}); }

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

    UIYesNo* question()
    {
        return dynamic_cast<UIYesNo*>(ui_state().elements[UIElement::NOTICE].get());
    }

    UIEnterText* prompt()
    {
        auto* text = dynamic_cast<UIEnterText*>(ui_state().elements[UIElement::NOTICE].get());
        return text && text->is_active() ? text : nullptr;
    }

    void close_dialog() { ui_state().elements[UIElement::NOTICE].reset(); }

    class ProbeFamily : public UIFamily
    {
    public:
        static constexpr uint16_t FOUND = BT_FOUND, INVITE_BUTTON = BT_INVITE, PRECEPTS_BUTTON = BT_PRECEPTS,
            LEAVE_BUTTON = BT_LEAVE, ACCEPT = BT_ACCEPT, DECLINE = BT_DECLINE;
        static constexpr uint16_t ALL[] = {BT_FOUND, BT_INVITE, BT_PRECEPTS, BT_LEAVE, BT_ACCEPT, BT_DECLINE};

        using UIFamily::button_pressed;
        using UIFamily::content;
        using UIFamily::counts;
        using UIFamily::first_row;
        using UIFamily::in_family;
        using UIFamily::invited;
        using UIFamily::precepts;
        using UIFamily::reputation;
        using UIFamily::row_rect;
        using UIFamily::rows;
        using UIFamily::status;
        using UIFamily::visible_rows;

        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        std::vector<uint16_t> shown_buttons() const
        {
            std::vector<uint16_t> ids;
            for (const auto id : ALL)
                if (shown(id)) ids.push_back(id);
            return ids;
        }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }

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

        // Crown glyphs drawn at the 14 CSS px size.
        size_t crowns() const
        {
            UIIcons::draw_glyph_in(UIIcons::Glyph::CROWN, Rectangle<int16_t>(0, Constants::ui_pixels(14), 0,
                Constants::ui_pixels(14)));
            const auto id = test_support::rgba_draws.back().id;
            test_support::rgba_draws.clear();
            draw(1.0f);
            return std::count_if(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
                [id](const auto& draw) { return draw.id == id; });
        }
    };

    ProbeFamily& window()
    {
        auto element = UI::get().get_element<UIFamily>();
        REQUIRE(element);
        return static_cast<ProbeFamily&>(*element);
    }

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            SocialState::get().clear();
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            status_lines.clear();
            next_sequence = 1;
            connected = true;
            statusbar_present = false;
            field() = TypedField{};
            field().active_ = true;
            field().owner_ = OWNER;
            viewport(1280, 720);
        }
        ~Fixture()
        {
            UI::get().state = std::make_unique<UIStateNull>();
            viewport(800, 600);
        }
    };

    using Buttons = std::vector<uint16_t>;

    const kitty_game_v1_FamilyMember& member(int32_t id)
    {
        const auto* found = family::find(SocialState::get().family().family, id);
        REQUIRE(found);
        return *found;
    }

    Relation relation_of(int32_t id) { return family::relation(SocialState::get().family().family, member(id), OWNER); }
}

TEST_CASE("The social model keeps its own copy of the family section and replaces it when present")
{
    Fixture fixture;
    const auto before = SocialState::get().revision();
    REQUIRE(apply_chart());
    CHECK(SocialState::get().revision() > before);
    const auto& state = SocialState::get().family();
    REQUIRE(state.has_family);
    CHECK_FALSE(state.has_invite);
    CHECK(state.family.leader_id == LEADER);
    CHECK(std::string(state.family.precepts) == "Be kind");
    REQUIRE(state.family.members_count == CHART.size());
    CHECK(std::string(state.family.members[5].name) == "Friend");
    CHECK(state.family.members[5].senior_id == OWNER);

    // A change without the family keeps it; an invitation-only section replaces it; an empty one clears it.
    kitty_game_v1_OwnerSocial other{};
    other.has_marriage = true;
    REQUIRE(SocialState::get().apply(other));
    CHECK(SocialState::get().family().has_family);
    REQUIRE(apply_invite(FRIEND));
    CHECK_FALSE(SocialState::get().family().has_family);
    REQUIRE(SocialState::get().family().has_invite);
    CHECK(std::string(SocialState::get().family().invite.senior_name) == "Friend");
    REQUIRE(clear_family());
    CHECK_FALSE(SocialState::get().family().has_invite);
    CHECK_FALSE(SocialState::get().family().has_family);

    // Invalid UTF-8 fails the copy and keeps the previous section.
    REQUIRE(apply_chart());
    REQUIRE_FALSE(apply({{{OWNER, "\xff\xfe", 0}}, OWNER}));
    CHECK(SocialState::get().family().family.members_count == CHART.size());
}

TEST_CASE("Relations place every pedigree member around the owner")
{
    Fixture fixture;
    REQUIRE(apply_chart());
    CHECK(relation_of(LEADER) == Relation::LEADER);
    CHECK(relation_of(GRAND) == Relation::GRAND_SENIOR);
    CHECK(relation_of(SENIOR) == Relation::SENIOR);
    CHECK(relation_of(OWNER) == Relation::OWNER);
    CHECK(relation_of(COUSIN) == Relation::CO_JUNIOR);
    CHECK(relation_of(FRIEND) == Relation::JUNIOR);
    CHECK(relation_of(SECOND) == Relation::JUNIOR);
    CHECK(relation_of(KID) == Relation::GRAND_JUNIOR);
    CHECK(relation_of(KID2) == Relation::GRAND_JUNIOR);
    CHECK(family::juniors(SocialState::get().family().family, OWNER) == 2);
    CHECK(family::juniors(SocialState::get().family().family, KID) == 0);
    CHECK(family::find(SocialState::get().family().family, 99) == nullptr);
    CHECK(family::find(SocialState::get().family().family, 0) == nullptr);

    // Kinship wins over leadership: a leading senior is the senior, a leading owner is the owner.
    REQUIRE(apply({{{LEADER, "Leader", 0}, {OWNER, "Player", LEADER}, {FRIEND, "Friend", OWNER}}}));
    CHECK(relation_of(LEADER) == Relation::SENIOR);
    REQUIRE(apply({LED, OWNER}));
    CHECK(relation_of(OWNER) == Relation::OWNER);
    CHECK(relation_of(FRIEND) == Relation::JUNIOR);

    // A member outside the owner's lines, as a stale chart could carry, is a plain member.
    REQUIRE(apply({{{LEADER, "Leader", 0}, {OWNER, "Player", LEADER}, {12, "Stray", 99}}}));
    CHECK(relation_of(12) == Relation::MEMBER);
    // Without the owner in the chart, only direct juniors and the leader are known.
    REQUIRE(apply({{{LEADER, "Leader", 0}, {FRIEND, "Friend", OWNER}, {GRAND, "Grand", LEADER}}}));
    CHECK(relation_of(LEADER) == Relation::LEADER);
    CHECK(relation_of(FRIEND) == Relation::JUNIOR);
    CHECK(relation_of(GRAND) == Relation::MEMBER);
}

TEST_CASE("Family rules: invite with a free junior seat or outside a family; the leader sets precepts and stays")
{
    Fixture fixture;
    const auto& state = SocialState::get().family();
    CHECK(family::may_invite(state, OWNER));
    CHECK_FALSE(family::may_leave(state, OWNER));
    CHECK_FALSE(family::may_set_precepts(state, OWNER));

    REQUIRE(apply_chart());
    CHECK_FALSE(family::may_invite(state, OWNER));
    CHECK(family::may_invite(state, FRIEND));
    CHECK(family::may_leave(state, OWNER));
    CHECK_FALSE(family::may_set_precepts(state, OWNER));
    CHECK(family::may_set_precepts(state, LEADER));
    CHECK_FALSE(family::may_leave(state, LEADER));

    REQUIRE(apply({LED, OWNER}));
    CHECK(family::may_invite(state, OWNER));
    CHECK(family::may_set_precepts(state, OWNER));
    CHECK_FALSE(family::may_leave(state, OWNER));
    CHECK(family::may_leave(state, FRIEND));
}

TEST_CASE("Family commands send the F23 envelopes and return their sequence")
{
    Fixture fixture;
    REQUIRE(apply_invite(SENIOR, "Senior"));
    CHECK(family::create() == 1);
    CHECK(family::invite("Friend") == 2);
    CHECK(family::answer(SENIOR, true) == 3);
    CHECK(family::answer(SENIOR, false) == 4);
    CHECK(family::leave() == 5);
    CHECK(family::set_precepts("Be kind") == 6);
    const std::vector<Command> expected{{CREATE}, {INVITE, "Friend"}, {ANSWER, {}, SENIOR, true},
        {ANSWER, {}, SENIOR, false}, {LEAVE}, {PRECEPTS, "Be kind"}};
    CHECK(commands == expected);
    const auto& pending = field().family_;
    REQUIRE(pending.size() == 6);
    CHECK(pending.at(1).accepted == "Founded your family.");
    CHECK(pending.at(1).refused == "You already belong to a family.");
    CHECK(pending.at(2).accepted == "Invited Friend to be your junior.");
    CHECK(pending.at(2).refused.rfind("Friend cannot be your junior.", 0) == 0);
    CHECK(pending.at(3).accepted == "You joined Senior's family.");
    CHECK(pending.at(3).refused == "That family invitation can no longer be accepted.");
    CHECK(pending.at(4).accepted == "Declined the family invitation.");
    CHECK(pending.at(4).refused == "That family invitation is no longer pending.");
    CHECK(pending.at(5).refused == "You cannot leave the family.");
    CHECK(pending.at(6).accepted == "Updated the family precepts.");
    CHECK(pending.at(6).refused == "Only the family leader sets the precepts.");

    // Accepting an invitation the model no longer lists names no senior.
    REQUIRE(clear_family());
    CHECK(family::answer(SENIOR, true) == 7);
    CHECK(field().family_.at(7).accepted == "You joined the family.");
}

TEST_CASE("Family commands outside the wire shape or the field send nothing")
{
    Fixture fixture;
    CHECK(family::invite("") == 0);
    CHECK(family::invite("FourteenChars!") == 0);
    CHECK(family::answer(0, true) == 0);
    CHECK(family::answer(-1, false) == 0);
    CHECK(family::set_precepts(std::string(family::PRECEPTS_LIMIT + 1, 'a')) == 0);
    CHECK(commands.empty());

    // Bounds: 1- and 13-byte names, senior 1, empty and 200-byte precepts.
    CHECK(family::invite("A") != 0);
    CHECK(family::invite("ThirteenChars") != 0);
    CHECK(family::answer(1, true) != 0);
    CHECK(family::set_precepts("") != 0);
    CHECK(family::set_precepts(std::string(family::PRECEPTS_LIMIT, 'a')) != 0);
    REQUIRE(commands.size() == 5);
    CHECK(commands[4].text.size() == family::PRECEPTS_LIMIT);

    field().active_ = false;
    CHECK(family::create() == 0);
    CHECK(family::leave() == 0);
    CHECK(family::invite("Friend") == 0);
    CHECK(commands.size() == 5);

    // A refused send records no pending command.
    field().active_ = true;
    connected = false;
    CHECK(family::leave() == 0);
    CHECK(field().family_.size() == 5);
}

TEST_CASE("Results reach the window and the status line once: white when accepted, red when refused or unavailable")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_chart());
    REQUIRE(UI::get().emplace<UIFamily>());
    auto& panel = window();

    const auto invite = family::invite("Kid");
    field().family_result(invite + 1, ACCEPTED);
    CHECK(status_lines.empty());
    field().family_result(invite, ACCEPTED);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("Invited Kid to be your junior."), UIChatbar::WHITE));
    CHECK(panel.status() == "Invited Kid to be your junior.");
    field().family_result(invite, REJECTED);
    CHECK(status_lines.size() == 1);

    // A refusal, as from FamilyCommandResult{REJECTED} or a protocol error.
    const auto leave = family::leave();
    field().family_result(leave, REJECTED);
    REQUIRE(status_lines.size() == 2);
    CHECK(status_lines[1] == std::make_pair(std::string("You cannot leave the family."), UIChatbar::RED));
    CHECK(panel.drew("You cannot leave the family."));

    // An outage names the registry, not the command's rule.
    const auto precepts = family::set_precepts("Hi");
    field().family_result(precepts, UNAVAILABLE);
    REQUIRE(status_lines.size() == 3);
    CHECK(status_lines[2] == std::make_pair(std::string("The family service is unavailable. The change may still appear later."),
        UIChatbar::RED));
    CHECK(panel.status() == status_lines[2].first);
    CHECK(field().family_.empty());

    // Without the window or the status bar the reply still settles the command.
    ui_state().elements[UIElement::FAMILY].reset();
    statusbar_present = false;
    const auto create = family::create();
    field().family_result(create, ACCEPTED);
    CHECK(field().family_.empty());
    CHECK(status_lines.size() == 3);
}

TEST_CASE("A new invitation asks once: Join accepts, Decline and Escape decline")
{
    Fixture fixture;
    REQUIRE(apply_invite(SENIOR, "Senior"));
    field().family_synced(true);
    auto* dialog = question();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Senior invited you to be their junior.");
    dialog->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{ANSWER, {}, SENIOR, true});

    // The same invitation again does not ask; another senior does, and Escape declines it.
    close_dialog();
    field().family_synced(true);
    CHECK_FALSE(question());
    REQUIRE(apply_invite(GRAND, "Grand"));
    field().family_synced(true);
    dialog = question();
    REQUIRE(dialog);
    CHECK(dialog->message_text == "Grand invited you to be their junior.");
    dialog->send_key(0, true, true);
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{ANSWER, {}, GRAND, false});

    // Answering No declines too, and an open window notes the sent answer.
    close_dialog();
    REQUIRE(UI::get().emplace<UIFamily>());
    REQUIRE(apply_invite(LEADER, "Leader"));
    field().family_synced(true);
    REQUIRE(question());
    question()->answer(false);
    REQUIRE(commands.size() == 3);
    CHECK(commands[2] == Command{ANSWER, {}, LEADER, false});
    CHECK(window().status() == "Sending...");

    // A cleared invitation forgets it, so the same one asks again; a nameless senior reads as someone.
    close_dialog();
    REQUIRE(clear_family());
    field().family_synced(true);
    CHECK_FALSE(question());
    REQUIRE(apply_invite(LEADER, ""));
    field().family_synced(true);
    REQUIRE(question());
    CHECK(question()->message_text == "Someone invited you to be their junior.");
}

TEST_CASE("A snapshot records its pending invitation without asking")
{
    Fixture fixture;
    REQUIRE(apply_invite(SENIOR));
    field().family_synced(false);
    CHECK_FALSE(question());
    field().family_synced(true);
    CHECK_FALSE(question());
    REQUIRE(apply_invite(GRAND));
    field().family_synced(true);
    CHECK(question());
    CHECK(commands.empty());
}

TEST_CASE("Outside a family the window offers Found and Add Junior; Add Junior asks for a name")
{
    Fixture fixture;
    ProbeFamily panel;
    CHECK_FALSE(panel.in_family());
    CHECK_FALSE(panel.invited());
    CHECK(panel.rows().empty());
    CHECK(panel.counts().empty());
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::FOUND, ProbeFamily::INVITE_BUTTON});
    CHECK(panel.drew("You are not in a family."));

    panel.press(ProbeFamily::FOUND);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{CREATE});
    CHECK(panel.status() == "Sending...");

    // The name is trimmed; blank names send nothing; Cancel sends nothing.
    panel.press(ProbeFamily::INVITE_BUTTON);
    REQUIRE(prompt());
    prompt()->entry.change_text("  Friend ");
    prompt()->submit();
    REQUIRE(commands.size() == 2);
    CHECK(commands[1] == Command{INVITE, "Friend"});
    CHECK_FALSE(prompt());
    panel.press(ProbeFamily::INVITE_BUTTON);
    REQUIRE(prompt());
    prompt()->entry.change_text("   ");
    prompt()->submit();
    panel.press(ProbeFamily::INVITE_BUTTON);
    REQUIRE(prompt());
    prompt()->send_key(0, true, true);
    CHECK(commands.size() == 2);

    // Hidden actions pressed directly send nothing.
    for (const auto id : {ProbeFamily::PRECEPTS_BUTTON, ProbeFamily::LEAVE_BUTTON, ProbeFamily::ACCEPT, ProbeFamily::DECLINE})
        panel.button_pressed(id);
    CHECK(commands.size() == 2);
    CHECK_FALSE(question());

    connected = false;
    panel.press(ProbeFamily::FOUND);
    CHECK(panel.status() == "The family command could not be sent.");
    CHECK(panel.drew("The family command could not be sent."));
}

TEST_CASE("A pending invitation shows as a card with Accept and Decline")
{
    Fixture fixture;
    REQUIRE(apply_invite(SENIOR, "Senior"));
    ProbeFamily panel;
    CHECK(panel.invited());
    CHECK(panel.drew("Senior invited you to be their junior."));
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::FOUND, ProbeFamily::INVITE_BUTTON, ProbeFamily::ACCEPT,
        ProbeFamily::DECLINE});
    panel.press(ProbeFamily::DECLINE);
    panel.press(ProbeFamily::ACCEPT);
    const std::vector<Command> expected{{ANSWER, {}, SENIOR, false}, {ANSWER, {}, SENIOR, true}};
    CHECK(commands == expected);

    // A cleared invitation hides the card on the next update.
    REQUIRE(clear_family());
    panel.update();
    CHECK_FALSE(panel.invited());
    CHECK_FALSE(panel.shown(ProbeFamily::ACCEPT));
}

TEST_CASE("In a family the chart lists the pedigree by generation with relations, reputation and presence")
{
    Fixture fixture;
    REQUIRE(apply_chart());
    ProbeFamily panel;
    CHECK(panel.in_family());
    CHECK(panel.counts() == "9 members - 5 generations");
    CHECK(panel.reputation() == "Reputation 70 / 700 - 7 today");
    CHECK(panel.precepts() == "Precepts: Be kind");
    CHECK(panel.drew("Leader Family"));

    const auto& rows = panel.rows();
    REQUIRE(rows.size() == CHART.size());
    const std::vector<std::pair<std::string, std::string>> expected{
        {"Leader", "Leader - Lv. 21 - Rep 10 / 100 - Channel 1"},
        {"Grand", "Senior's senior - Lv. 22 - Rep 20 / 200 - Channel 1"},
        {"Senior", "Senior - Lv. 23 - Rep 30 / 300 - Channel 1"},
        {"Player", "You - Lv. 27 - Rep 70 / 700 - Channel 1"},
        {"Cousin", "Co-junior - Lv. 24 - Rep 40 / 400 - Channel 1"},
        {"Friend", "Junior - Lv. 28 - Rep 80 / 800 - Channel 1"},
        {"Kid", "Junior of Friend - Lv. 30 - Rep 100 / 1000 - Channel 1"},
        {"Second", "Junior - Lv. 29 - Rep 90 / 900 - Offline"},
        {"Kid2", "Junior of Second - Lv. 31 - Rep 110 / 1100 - Channel 1"}};
    const std::vector<int> depths{0, 1, 2, 3, 3, 4, 5, 4, 5};
    for (size_t i = 0; i < rows.size(); ++i)
    {
        CAPTURE(i);
        CHECK(rows[i].name == expected[i].first);
        CHECK(rows[i].detail == expected[i].second);
        CHECK(rows[i].depth == depths[i]);
        CHECK(rows[i].leader == (i == 0));
        CHECK(rows[i].owner == (i == 3));
    }
    CHECK_FALSE(rows[7].online);

    // Deeper generations sit further right; the leader's card wears the crown.
    REQUIRE(panel.visible_rows() >= 5);
    for (size_t slot = 1; slot < 4; ++slot) CHECK(panel.row_rect(slot).l() > panel.row_rect(slot - 1).l());
    CHECK(panel.row_rect(4).l() == panel.row_rect(3).l());
    CHECK(panel.crowns() == 1);

    // Two juniors fill the seats; a junior may leave but not set precepts.
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::LEAVE_BUTTON});
}

TEST_CASE("Leave asks first and names the senior; Stay sends nothing")
{
    Fixture fixture;
    REQUIRE(apply_chart());
    ProbeFamily panel;
    panel.press(ProbeFamily::LEAVE_BUTTON);
    REQUIRE(question());
    CHECK(question()->message_text == "Leave Senior? Your juniors leave with you and start a new family.");
    question()->answer(false);
    CHECK(commands.empty());
    close_dialog();
    panel.press(ProbeFamily::LEAVE_BUTTON);
    REQUIRE(question());
    question()->answer(true);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{LEAVE});
}

TEST_CASE("The leader sets precepts and adds juniors but cannot leave; counts read in the singular")
{
    Fixture fixture;
    REQUIRE(apply({{{OWNER, "Player", 0}}, OWNER, "", 0, "", 1, 1}));
    ProbeFamily panel;
    CHECK(panel.counts() == "1 member - 1 generation");
    CHECK(panel.precepts() == "No precepts yet.");
    CHECK(panel.rows().size() == 1);
    CHECK(panel.rows()[0].depth == 0);
    CHECK(panel.rows()[0].detail == "You - Lv. 27 - Rep 70 / 700 - Channel 1");
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::INVITE_BUTTON, ProbeFamily::PRECEPTS_BUTTON});

    panel.press(ProbeFamily::PRECEPTS_BUTTON);
    REQUIRE(prompt());
    CHECK(prompt()->entry.get_limit() == family::PRECEPTS_LIMIT);
    prompt()->entry.change_text("  Help each other  ");
    prompt()->submit();
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{PRECEPTS, "Help each other"});

    // Two juniors take the last seat away.
    REQUIRE(apply({{{OWNER, "Player", 0}, {FRIEND, "Friend", OWNER}, {SECOND, "Second", OWNER}}, OWNER}));
    panel.update();
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::PRECEPTS_BUTTON});

    // Leaving the family on another client empties the chart on the next update.
    REQUIRE(clear_family());
    panel.update();
    CHECK_FALSE(panel.in_family());
    CHECK(panel.rows().empty());
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::FOUND, ProbeFamily::INVITE_BUTTON});
}

TEST_CASE("The window fits every viewport; cards scroll when the chart is taller")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        for (const auto& section : {Section{CHART}, Section{CHART, LEADER, "Be kind", SENIOR, "Senior"}})
        {
            REQUIRE(apply(section));
            ProbeFamily panel;
            const auto area = panel.content();
            for (const auto id : panel.shown_buttons())
            {
                CAPTURE(id);
                CHECK(inside(area, panel.area(id)));
                CHECK(panel.area(id).height() >= Constants::ui_pixels(44));
                for (const auto other : panel.shown_buttons())
                    if (other < id) CHECK_FALSE(panel.area(id).overlaps(panel.area(other)));
            }
            const size_t shown = std::min(panel.visible_rows(), panel.rows().size());
            REQUIRE(shown >= 1);
            for (size_t slot = 0; slot < shown; ++slot)
            {
                CAPTURE(slot);
                CHECK(inside(area, panel.row_rect(slot)));
                for (const auto id : panel.shown_buttons()) CHECK_FALSE(panel.row_rect(slot).overlaps(panel.area(id)));
                if (slot) CHECK(panel.row_rect(slot).t() > panel.row_rect(slot - 1).b());
            }

            // The wheel scrolls one card at a time within the chart.
            if (panel.visible_rows() < panel.rows().size())
            {
                panel.send_scroll(-1);
                CHECK(panel.first_row() == 1);
                for (int i = 0; i < 20; ++i) panel.send_scroll(-1);
                CHECK(panel.first_row() == panel.rows().size() - panel.visible_rows());
                panel.send_scroll(1);
                CHECK(panel.first_row() == panel.rows().size() - panel.visible_rows() - 1);
            }
        }
    }
}
