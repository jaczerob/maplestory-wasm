#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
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
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIFamily.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/Net/Family.h"
#include "client/Net/SocialState.h"
#include "client/Net/TypedField.h"
#include "client/Util/Misc.h"
#undef private

using namespace jrc;
using family::Relation;
using game::SocialState;
using game::TypedField;

namespace
{
    // One sent command, with its strings copied before the caller's buffers go away; id is the senior, entitlement
    // or summoner.
    struct Command
    {
        pb_size_t body;
        std::string text;
        int32_t id = 0;
        bool accept = false;
        bool operator==(const Command& o) const
        {
            return body == o.body && text == o.text && id == o.id && accept == o.accept;
        }
    };

    std::vector<Command> commands;
    std::vector<std::pair<std::string, kitty_game_v1_ChatChannel>> said;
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
    constexpr pb_size_t USE = kitty_game_v1_ClientEnvelope_use_family_entitlement_tag;
    constexpr pb_size_t SUMMON_ANSWER = kitty_game_v1_ClientEnvelope_answer_family_summon_tag;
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
            sent.id = cmd.body.answer_family_invite.senior_id;
            sent.accept = cmd.body.answer_family_invite.accept;
            break;
        case USE:
            sent.id = cmd.body.use_family_entitlement.entitlement_id;
            sent.text = cmd.body.use_family_entitlement.target_name;
            break;
        case SUMMON_ANSWER:
            sent.id = cmd.body.answer_family_summon.inviter_id;
            sent.accept = cmd.body.answer_family_summon.accept;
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
    // PanelList links its inventory helper and mesos label; the entitlement list uses neither.
    uint8_t Inventory::get_slotmax(InventoryType::Id) const { return 0; }
    int32_t Inventory::get_item_id(InventoryType::Id, int16_t) const { return 0; }
    int32_t Inventory::get_item_count(InventoryType::Id, int16_t) const { return 0; }
    void string_format::split_number(std::string&) {}
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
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

    // A family section built from temporaries, so the model must keep its own copy. Rates with a zero expiry are
    // absent; a nonzero reputation replaces the owner's.
    struct Section
    {
        std::vector<MemberSpec> members;
        int32_t leader = LEADER;
        const char* precepts = "Be kind";
        int32_t invite = 0;
        const char* inviter = "Friend";
        int32_t total = 0, generations = 5;
        int32_t reputation = 0;
        std::vector<int32_t> used;
        int32_t summoner = 0;
        const char* summoner_name = "Leader";
        kitty_game_v1_FamilyRate exp{}, drop{}, party_exp{}, party_drop{};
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
            member.reputation = m.id == OWNER && section.reputation ? section.reputation : m.id * 10;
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
        auto used = section.used;
        owner.family.used_entitlement_ids_count = static_cast<pb_size_t>(used.size());
        owner.family.used_entitlement_ids = used.data();
        owner.has_summon = section.summoner != 0;
        owner.summon = {section.summoner, const_cast<char*>(section.summoner_name), const_cast<char*>("Leader")};
        owner.family.has_exp_rate = section.exp.expires_unix_ms != 0;
        owner.family.exp_rate = section.exp;
        owner.family.has_drop_rate = section.drop.expires_unix_ms != 0;
        owner.family.drop_rate = section.drop;
        owner.has_party_exp_rate = section.party_exp.expires_unix_ms != 0;
        owner.party_exp_rate = section.party_exp;
        owner.has_party_drop_rate = section.party_drop.expires_unix_ms != 0;
        owner.party_drop_rate = section.party_drop;
        return SocialState::get().apply(social);
    }

    bool apply_marriage(int32_t partner, bool online = true)
    {
        kitty_game_v1_OwnerSocial social{};
        social.has_marriage = true;
        social.marriage = {partner, online, online ? 2 : 0};
        return SocialState::get().apply(social);
    }

    // A section where the owner leads with one junior and holds reputation for every entitlement.
    Section rich(std::vector<int32_t> used = {})
    {
        Section section{LED, OWNER};
        section.reputation = 6000;
        section.used = std::move(used);
        return section;
    }

    int64_t from_now(int64_t ms) { return family::now_ms() + ms; }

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
            LEAVE_BUTTON = BT_LEAVE, ACCEPT = BT_ACCEPT, DECLINE = BT_DECLINE, GO = BT_GO, STAY = BT_STAY,
            USE_BUTTON = BT_USE;
        static constexpr uint16_t ALL[] = {BT_FOUND, BT_INVITE, BT_PRECEPTS, BT_LEAVE, BT_ACCEPT, BT_DECLINE, BT_GO,
            BT_STAY, BT_USE};
        static constexpr size_t CHART_TAB = CHART, PERKS_TAB = ENTITLEMENTS;

        using UIFamily::button_pressed;
        using UIFamily::content;
        using UIFamily::counts;
        using UIFamily::entitlements;
        using UIFamily::rates;
        using UIFamily::select_tab;
        using UIFamily::selected_tab;
        using UIFamily::spouse;
        using UIFamily::summoned;
        using UIFamily::tab_bounds;
        using UIFamily::first_row;
        using UIFamily::in_family;
        using UIFamily::invited;
        using UIFamily::precepts;
        using UIFamily::reputation;
        using UIFamily::row_rect;
        using UIFamily::rows;
        using UIFamily::status;
        using UIFamily::visible_rows;

        bool shown(uint16_t id) const { return buttons.at(id)->is_visible(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }
        // Scrolls the entitlement row into view and taps it.
        void pick(size_t row)
        {
            for (int i = 0; i < 20; ++i) send_scroll(1);
            for (int i = 0; i < 20 && entitlements().row_bounds(row).empty(); ++i) send_scroll(-1);
            tap(center(entitlements().row_bounds(row)));
        }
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
            said.clear();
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

TEST_CASE("The senior learns how its invitation was answered in the window and the status line")
{
    Fixture fixture;
    statusbar_present = true;
    REQUIRE(apply_chart());
    REQUIRE(UI::get().emplace<UIFamily>());
    auto& panel = window();

    field().family_answered({8, const_cast<char*>("Kid"), true});
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("Kid joined your family."), UIChatbar::WHITE));
    CHECK(panel.status() == "Kid joined your family.");

    field().family_answered({9, const_cast<char*>("Pip"), false});
    REQUIRE(status_lines.size() == 2);
    CHECK(status_lines[1] == std::make_pair(std::string("Pip declined your family invitation."), UIChatbar::RED));
    CHECK(panel.drew("Pip declined your family invitation."));

    // Without the window or the status bar nothing breaks; a missing name reads empty.
    ui_state().elements[UIElement::FAMILY].reset();
    statusbar_present = false;
    field().family_answered({10, nullptr, true});
    CHECK(status_lines.size() == 2);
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

TEST_CASE("Entitlement rules: a member spends current reputation on each entitlement once a day")
{
    Fixture fixture;
    const auto& state = SocialState::get().family();
    CHECK(family::ENTITLEMENTS.size() == 11);
    const int32_t costs[] = {300, 500, 700, 800, 1000, 1200, 1500, 2000, 2500, 4000, 5000};
    for (int32_t id = 0; id < 11; ++id)
    {
        CAPTURE(id);
        CHECK(family::ENTITLEMENTS[id].cost == costs[id]);
        CHECK(family::targeted(id) == (id <= 1));
        CHECK_FALSE(family::may_use(state, OWNER, id));
    }

    REQUIRE(apply(rich({2, 9})));
    CHECK(family::used_today(state.family, 2));
    CHECK(family::used_today(state.family, 9));
    CHECK_FALSE(family::used_today(state.family, 3));
    CHECK(family::may_use(state, OWNER, 0));
    CHECK(family::may_use(state, OWNER, 10));
    CHECK_FALSE(family::may_use(state, OWNER, 2));
    CHECK_FALSE(family::may_use(state, OWNER, 9));
    CHECK_FALSE(family::may_use(state, OWNER, -1));
    CHECK_FALSE(family::may_use(state, OWNER, 11));
    // Another member's reputation does not count; a character outside the chart uses nothing.
    CHECK_FALSE(family::may_use(state, FRIEND, 0));
    CHECK_FALSE(family::may_use(state, 99, 0));

    // Exactly the cost is enough; one short is not.
    auto section = rich();
    section.reputation = 800;
    REQUIRE(apply(section));
    CHECK(family::may_use(state, OWNER, 3));
    CHECK_FALSE(family::may_use(state, OWNER, 4));
}

TEST_CASE("Entitlement commands send UseFamilyEntitlement with texts for each kind")
{
    Fixture fixture;
    CHECK(family::use(family::REUNION, "Friend") == 1);
    CHECK(family::use(family::SUMMON, "Friend") == 2);
    CHECK(family::use(2) == 3);
    CHECK(family::use(family::BONDING) == 4);
    CHECK(family::use(9) == 5);
    CHECK(family::use(10) == 6);
    const std::vector<Command> expected{{USE, "Friend", 0}, {USE, "Friend", 1}, {USE, "", 2}, {USE, "", 4}, {USE, "", 9},
        {USE, "", 10}};
    CHECK(commands == expected);
    const auto& pending = field().family_;
    CHECK(pending.at(1).accepted == "Teleported to Friend.");
    CHECK(pending.at(1).refused.rfind("Could not teleport to Friend.", 0) == 0);
    CHECK(pending.at(2).accepted == "Asked Friend to come to your map. The reputation is spent when they accept.");
    CHECK(pending.at(2).refused.rfind("Could not summon Friend.", 0) == 0);
    CHECK(pending.at(3).accepted == "My Drop Rate 1.5x (15 min) is active.");
    CHECK(pending.at(3).refused == "Could not use My Drop Rate 1.5x (15 min). It costs 700 reputation once a day.");
    CHECK(pending.at(4).refused == "Family Bonding (30 min) needs six of your juniors online.");
    CHECK(pending.at(5).refused == "My Party Drop Rate 2x (30 min) needs your party on your map.");
    CHECK(pending.at(6).accepted == "My Party EXP 2x (30 min) is active.");
    CHECK(pending.at(6).refused == "My Party EXP 2x (30 min) needs your party on your map.");
}

TEST_CASE("Entitlement commands outside the wire shape or the field send nothing")
{
    Fixture fixture;
    CHECK(family::use(-1) == 0);
    CHECK(family::use(11) == 0);
    CHECK(family::use(family::REUNION) == 0);
    CHECK(family::use(family::SUMMON, "FourteenChars!") == 0);
    CHECK(family::use(2, "Friend") == 0);
    CHECK(family::answer_summon(0, true) == 0);
    CHECK(family::answer_summon(-1, false) == 0);
    CHECK(commands.empty());

    // Bounds: ids 0 and 10, 1- and 13-byte targets, summoner 1.
    CHECK(family::use(family::REUNION, "A") != 0);
    CHECK(family::use(family::SUMMON, "ThirteenChars") != 0);
    CHECK(family::use(10) != 0);
    CHECK(family::answer_summon(1, true) != 0);
    CHECK(commands.size() == 4);

    field().active_ = false;
    CHECK(family::use(2) == 0);
    CHECK(family::answer_summon(LEADER, true) == 0);
    field().active_ = true;
    connected = false;
    CHECK(family::use(2) == 0);
    CHECK(field().family_.size() == 4);
}

TEST_CASE("Summon answers send AnswerFamilySummon and name the listed summoner")
{
    Fixture fixture;
    auto section = rich();
    section.summoner = LEADER;
    REQUIRE(apply(section));
    CHECK(family::answer_summon(LEADER, true) == 1);
    CHECK(family::answer_summon(LEADER, false) == 2);
    // Another summoner than the listed one is not named.
    CHECK(family::answer_summon(GRAND, true) == 3);
    const std::vector<Command> expected{{SUMMON_ANSWER, {}, LEADER, true}, {SUMMON_ANSWER, {}, LEADER, false},
        {SUMMON_ANSWER, {}, GRAND, true}};
    CHECK(commands == expected);
    const auto& pending = field().family_;
    CHECK(pending.at(1).accepted == "You went to Leader's map.");
    CHECK(pending.at(1).refused == "That summon can no longer be accepted.");
    CHECK(pending.at(2).accepted == "Declined the family summon.");
    CHECK(pending.at(2).refused == "That summon is no longer pending.");
    CHECK(pending.at(3).accepted == "You answered the summon.");

    // A refused summon answer is red in the window and the status line.
    statusbar_present = true;
    REQUIRE(UI::get().emplace<UIFamily>());
    field().family_result(1, REJECTED);
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("That summon can no longer be accepted."), UIChatbar::RED));
    CHECK(window().status() == "That summon can no longer be accepted.");
    field().family_result(2, ACCEPTED);
    CHECK(status_lines[1] == std::make_pair(std::string("Declined the family summon."), UIChatbar::WHITE));
}

TEST_CASE("A new summon asks once: Go accepts, Stay and Escape decline; a snapshot only records it")
{
    Fixture fixture;
    auto section = rich();
    section.summoner = LEADER;
    REQUIRE(apply(section));
    field().family_synced(false);
    CHECK_FALSE(question());
    field().family_synced(true);
    CHECK_FALSE(question());

    section.summoner = FRIEND;
    section.summoner_name = "Friend";
    REQUIRE(apply(section));
    field().family_synced(true);
    REQUIRE(question());
    CHECK(question()->message_text == "Friend summons you to their map.");
    question()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{SUMMON_ANSWER, {}, FRIEND, true});

    // A cleared summon forgets it, so the same one asks again; Escape declines; No declines.
    close_dialog();
    REQUIRE(apply(rich()));
    field().family_synced(true);
    CHECK_FALSE(question());
    REQUIRE(apply(section));
    field().family_synced(true);
    REQUIRE(question());
    question()->send_key(0, true, true);
    CHECK(commands.back() == Command{SUMMON_ANSWER, {}, FRIEND, false});
    close_dialog();
    REQUIRE(UI::get().emplace<UIFamily>());
    section.summoner = LEADER;
    section.summoner_name = "";
    REQUIRE(apply(section));
    field().family_synced(true);
    REQUIRE(question());
    CHECK(question()->message_text == "A family member summons you to their map.");
    question()->answer(false);
    CHECK(commands.back() == Command{SUMMON_ANSWER, {}, LEADER, false});
    CHECK(window().status() == "Sending...");
    CHECK(commands.size() == 3);
}

TEST_CASE("An invitation and a summon in one change both register; the summon's question shows")
{
    Fixture fixture;
    auto section = rich();
    section.invite = SENIOR;
    section.inviter = "Senior";
    section.summoner = LEADER;
    REQUIRE(apply(section));
    field().family_synced(true);
    REQUIRE(question());
    CHECK(question()->message_text == "Leader summons you to their map.");
    ProbeFamily panel;
    CHECK(panel.invited());
    CHECK(panel.summoned());
    CHECK(panel.drew("Senior invited you to be their junior."));
    CHECK(panel.drew("Leader summons you to their map."));
}

TEST_CASE("A pending summon shows on the chart with Go and Decline")
{
    Fixture fixture;
    auto section = rich();
    section.summoner = LEADER;
    REQUIRE(apply(section));
    ProbeFamily panel;
    CHECK(panel.summoned());
    CHECK_FALSE(panel.invited());
    CHECK(panel.drew("Leader summons you to their map."));
    CHECK(panel.shown(ProbeFamily::GO));
    CHECK(panel.shown(ProbeFamily::STAY));
    panel.press(ProbeFamily::STAY);
    panel.press(ProbeFamily::GO);
    const std::vector<Command> expected{{SUMMON_ANSWER, {}, LEADER, false}, {SUMMON_ANSWER, {}, LEADER, true}};
    CHECK(commands == expected);

    // Not on the Entitlements tab; a cleared summon hides the card.
    panel.select_tab(ProbeFamily::PERKS_TAB);
    CHECK_FALSE(panel.shown(ProbeFamily::GO));
    panel.select_tab(ProbeFamily::CHART_TAB);
    REQUIRE(apply(rich()));
    panel.update();
    CHECK_FALSE(panel.summoned());
    CHECK_FALSE(panel.shown(ProbeFamily::GO));
    panel.button_pressed(ProbeFamily::GO);
    CHECK(commands.size() == 2);
}

TEST_CASE("The Entitlements tab shows in a family only and lists costs and today's use")
{
    Fixture fixture;
    {
        ProbeFamily outside;
        CHECK(outside.tab_bounds(ProbeFamily::CHART_TAB).empty());
        CHECK(outside.tab_bounds(ProbeFamily::PERKS_TAB).empty());
        CHECK_FALSE(outside.shown(ProbeFamily::USE_BUTTON));
    }

    auto section = rich({3});
    section.reputation = 1000;
    REQUIRE(apply(section));
    ProbeFamily panel;
    CHECK_FALSE(panel.tab_bounds(ProbeFamily::PERKS_TAB).empty());
    panel.tap(center(panel.tab_bounds(ProbeFamily::PERKS_TAB)));
    REQUIRE(panel.selected_tab() == ProbeFamily::PERKS_TAB);
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::USE_BUTTON});
    CHECK_FALSE(panel.enabled(ProbeFamily::USE_BUTTON));
    CHECK(panel.reputation() == "Reputation 1000 / 700 - 7 today");
    CHECK(panel.rates() == "No active rates.");

    const auto& rows = panel.entitlements().rows;
    REQUIRE(rows.size() == 11);
    CHECK(rows[0].name == "Family Reunion");
    CHECK(rows[0].detail == "300 rep");
    CHECK(rows[0].note == "Once a day");
    CHECK(rows[3].note == "Used today");
    CHECK(rows[4].note == "Once a day");
    CHECK(rows[5].note == "Needs 200 more");
    CHECK(rows[10].note == "Needs 4000 more");
    CHECK(rows[4].description == family::ENTITLEMENTS[4].description);

    // Leaving the family returns to the chart without tabs.
    REQUIRE(clear_family());
    panel.update();
    CHECK(panel.selected_tab() == ProbeFamily::CHART_TAB);
    CHECK(panel.tab_bounds(ProbeFamily::PERKS_TAB).empty());
    CHECK(panel.shown_buttons() == Buttons{ProbeFamily::FOUND, ProbeFamily::INVITE_BUTTON});
}

TEST_CASE("Use spends on the selected entitlement after a confirmation; targeted ones ask for a name")
{
    Fixture fixture;
    REQUIRE(apply(rich({5})));
    REQUIRE(UI::get().emplace<UIFamily>());
    auto& panel = window();
    panel.select_tab(ProbeFamily::PERKS_TAB);
    REQUIRE(panel.entitlements().visible() >= 1);

    // A rate asks first; Cancel sends nothing, Use sends.
    panel.send_scroll(-1);
    panel.send_scroll(1);
    panel.pick(2);
    CHECK(panel.entitlements().selected() == 2);
    REQUIRE(panel.enabled(ProbeFamily::USE_BUTTON));
    panel.press(ProbeFamily::USE_BUTTON);
    REQUIRE(question());
    CHECK(question()->message_text == "Spend 700 reputation on My Drop Rate 1.5x (15 min)?");
    question()->answer(false);
    CHECK(commands.empty());
    close_dialog();
    panel.press(ProbeFamily::USE_BUTTON);
    REQUIRE(question());
    question()->answer(true);
    REQUIRE(commands.size() == 1);
    CHECK(commands[0] == Command{USE, "", 2});
    CHECK(panel.status() == "Sending...");
    close_dialog();

    // Reunion and summon ask for the member's name, trimmed; blank and Cancel send nothing.
    for (const int32_t id : {family::REUNION, family::SUMMON})
    {
        CAPTURE(id);
        panel.pick(static_cast<size_t>(id));
        panel.press(ProbeFamily::USE_BUTTON);
        REQUIRE(prompt());
        CHECK(prompt()->entry.get_limit() == family::NAME_LIMIT);
        prompt()->entry.change_text("   ");
        prompt()->submit();
        panel.press(ProbeFamily::USE_BUTTON);
        REQUIRE(prompt());
        prompt()->send_key(0, true, true);
        panel.press(ProbeFamily::USE_BUTTON);
        REQUIRE(prompt());
        prompt()->entry.change_text(" Friend  ");
        prompt()->submit();
        CHECK(commands.back() == Command{USE, "Friend", id});
    }
    CHECK(commands.size() == 3);

    // A used entitlement disables Use, and pressing it anyway sends nothing.
    panel.pick(5);
    CHECK(panel.entitlements().selected() == 5);
    CHECK_FALSE(panel.enabled(ProbeFamily::USE_BUTTON));
    panel.button_pressed(ProbeFamily::USE_BUTTON);
    CHECK_FALSE(question());
    CHECK_FALSE(prompt());
    CHECK(commands.size() == 3);

    // Spending the reputation elsewhere disables the selection on the next update.
    panel.pick(10);
    CHECK(panel.enabled(ProbeFamily::USE_BUTTON));
    auto poor = rich();
    poor.reputation = 100;
    REQUIRE(apply(poor));
    panel.update();
    CHECK_FALSE(panel.enabled(ProbeFamily::USE_BUTTON));

    // A closed socket reports that nothing was sent.
    REQUIRE(apply(rich()));
    panel.update();
    connected = false;
    panel.press(ProbeFamily::USE_BUTTON);
    REQUIRE(question());
    question()->answer(true);
    CHECK(panel.status() == "The family command could not be sent.");
}

TEST_CASE("Active rates list own and party rates until they lapse")
{
    Fixture fixture;
    auto section = rich();
    section.exp = {150, from_now(600000)};
    section.drop = {200, from_now(-1000)};
    section.party_exp = {200, from_now(900000)};
    section.party_drop = {200, from_now(150)};
    REQUIRE(apply(section));

    const auto rates = family::active_rates(SocialState::get().family(), family::now_ms());
    REQUIRE(rates.size() == 3);
    CHECK(rates[0].label == "EXP 150%");
    CHECK(rates[1].label == "Party EXP 200%");
    CHECK(rates[2].label == "Party drop 200%");
    CHECK(rates[0].expires_ms == section.exp.expires_unix_ms);
    CHECK(family::active_rates(SocialState::get().family(), section.party_exp.expires_unix_ms).empty());

    ProbeFamily panel;
    panel.select_tab(ProbeFamily::PERKS_TAB);
    CHECK(panel.rates().rfind("Active: EXP 150% until ", 0) == 0);
    CHECK(panel.rates().find("Party drop 200% until ") != std::string::npos);
    CHECK(panel.rates().find("Drop 200%") == std::string::npos);

    // The panel refreshes itself when the earliest rate lapses.
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    panel.update();
    CHECK(panel.rates().find("Party drop") == std::string::npos);
    CHECK(panel.rates().find("Party EXP 200%") != std::string::npos);

    // Outside a family the party rates still count; own rates need the family.
    kitty_game_v1_OwnerSocial social{};
    social.has_family = true;
    social.family.has_party_exp_rate = true;
    social.family.party_exp_rate = {200, from_now(60000)};
    REQUIRE(SocialState::get().apply(social));
    const auto party = family::active_rates(SocialState::get().family(), family::now_ms());
    REQUIRE(party.size() == 1);
    CHECK(party[0].label == "Party EXP 200%");
}

TEST_CASE("The chart band shows the spouse's presence while married")
{
    Fixture fixture;
    REQUIRE(apply_chart());
    {
        ProbeFamily panel;
        CHECK(panel.spouse().empty());
    }

    // A partner in the pedigree is named; others read as the spouse; offline shows.
    REQUIRE(apply_marriage(FRIEND));
    ProbeFamily panel;
    CHECK(panel.spouse() == "Spouse Friend - Channel 2");
    CHECK(panel.drew("Spouse Friend - Channel 2"));
    REQUIRE(apply_marriage(99, false));
    panel.update();
    CHECK(panel.spouse() == "Spouse - Offline");

    // Outside a family the band holds only the spouse line; divorce clears it.
    REQUIRE(clear_family());
    panel.update();
    CHECK(panel.spouse() == "Spouse - Offline");
    CHECK(panel.drew("Spouse - Offline"));
    CHECK(panel.drew("You are not in a family."));
    REQUIRE(apply_marriage(0));
    panel.update();
    CHECK(panel.spouse().empty());
    CHECK_FALSE(panel.drew("Spouse - Offline"));
}

TEST_CASE("Spouse chat: the chat bar's Spouse tab sends typed spouse lines; lines and refusals print")
{
    Fixture fixture;
    UIChatbar bar{Point<int16_t>{}};
    bar.set_layout(UnifiedHudLayout::current());
    bar.update();
    bar.focus_chatfield();
    const auto lines = bar.lines.size();
    const auto submit = [&](const std::string& text) {
        bar.chatfield.add_string(text);
        bar.chatfield.send_key(KeyType::ACTION, KeyAction::RETURN, true);
    };

    bar.set_chat_target(UIChatbar::CHT_SPOUSE);
    submit("hi dear");
    REQUIRE(said.size() == 1);
    CHECK(said[0] == std::make_pair(std::string("hi dear"), kitty_game_v1_ChatChannel_CHAT_CHANNEL_SPOUSE));
    CHECK(bar.lines.size() == lines);
    submit("   ");
    CHECK(said.size() == 1);

    // The last tab is Spouse.
    CHECK(UIChatbar::NUM_TABS == 7);
    CHECK(bar.tab_labels[6].get_text() == "Spouse");

    // Received lines and refusals reach the status line.
    statusbar_present = true;
    field().spouse_chat("Friend", "hello");
    REQUIRE(status_lines.size() == 1);
    CHECK(status_lines[0] == std::make_pair(std::string("[Spouse] Friend: hello"), UIChatbar::WHITE));
    field().spouse_result(kitty_game_v1_ChatOutcome_CHAT_OUTCOME_DELIVERED);
    CHECK(status_lines.size() == 1);
    field().spouse_result(kitty_game_v1_ChatOutcome_CHAT_OUTCOME_REJECTED);
    REQUIRE(status_lines.size() == 2);
    CHECK(status_lines[1] == std::make_pair(std::string("You are not married."), UIChatbar::RED));
    REQUIRE(apply_marriage(FRIEND, false));
    field().spouse_result(kitty_game_v1_ChatOutcome_CHAT_OUTCOME_REJECTED);
    REQUIRE(status_lines.size() == 3);
    CHECK(status_lines[2] == std::make_pair(std::string("Your spouse is not online on this channel."), UIChatbar::RED));

    // Without the status bar nothing prints.
    statusbar_present = false;
    field().spouse_chat("Friend", "hello");
    field().spouse_result(kitty_game_v1_ChatOutcome_CHAT_OUTCOME_REJECTED);
    CHECK(status_lines.size() == 3);
}

TEST_CASE("Both tabs fit every viewport with prompts, the spouse line and the entitlement list")
{
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        Fixture fixture;
        viewport(view.width, view.height, view.touch);
        auto section = rich();
        section.members = CHART;
        section.invite = SENIOR;
        section.summoner = LEADER;
        REQUIRE(apply(section));
        REQUIRE(apply_marriage(FRIEND));
        ProbeFamily panel;
        for (const auto tab : {ProbeFamily::CHART_TAB, ProbeFamily::PERKS_TAB})
        {
            CAPTURE(tab);
            panel.select_tab(tab);
            const auto area = panel.content();
            for (const auto id : panel.shown_buttons())
            {
                CAPTURE(id);
                CHECK(inside(area, panel.area(id)));
                CHECK(panel.area(id).height() >= Constants::ui_pixels(44));
                for (const auto other : panel.shown_buttons())
                    if (other < id) CHECK_FALSE(panel.area(id).overlaps(panel.area(other)));
            }
            if (tab == ProbeFamily::CHART_TAB)
            {
                // The summon always shows; on short screens the band and then the invitation give way.
                CHECK(panel.shown(ProbeFamily::GO));
                if (view.height >= 720) CHECK(panel.shown(ProbeFamily::ACCEPT));
                if (view.height >= 720) CHECK(panel.drew("Spouse Friend - Channel 2"));
                REQUIRE(panel.visible_rows() >= 1);
                CHECK(inside(area, panel.row_rect(0)));
                for (const auto id : panel.shown_buttons()) CHECK_FALSE(panel.row_rect(0).overlaps(panel.area(id)));
                continue;
            }
            const auto& list = panel.entitlements();
            REQUIRE(list.visible() >= 1);
            for (size_t row = 0; row < std::min(list.visible(), list.size()); ++row)
            {
                CAPTURE(row);
                CHECK(inside(area, list.row_bounds(row)));
                for (const auto id : panel.shown_buttons()) CHECK_FALSE(list.row_bounds(row).overlaps(panel.area(id)));
            }
            for (int i = 0; i < 20; ++i) panel.send_scroll(-1);
            CHECK(list.first() == list.size() - std::min(list.visible(), list.size()));
        }
    }
}
