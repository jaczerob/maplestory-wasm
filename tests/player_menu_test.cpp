#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <deque>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "support/hud_doubles.h"

// Tests arm the field, read its pending commands and swap the UI state directly.
#define private public
#include "client/Net/TypedField.h"
#include "client/IO/UI.h"
#undef private
#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/MapleMap/MapChars.h"
#include "client/IO/UITypes/UIPlayerMenu.h"
#include "client/IO/UITypes/UIReport.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/Guild.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/Party.h"
#include "client/Net/PlayerInfo.h"
#include "client/Net/Trade.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t OWNER = 7, TARGET = 42;

    // Commands the field sent, the sequence the next one gets, and whether the session accepts it.
    std::vector<ClientEnvelope> commands;
    uint64_t next_sequence = 0;
    bool send_ok = true;
    std::vector<std::string> invites, drafts, guild_invites, trades;
    // The sequence the guild seam double returns; zero is an unsent invitation.
    uint64_t guild_sequence = 1;
    // False makes the trade seam report an unsent invite.
    bool trade_ok = true;
}

namespace jrc::game
{
    TypedField& TypedField::get()
    {
        static TypedField field;
        return field;
    }

    uint64_t TypedField::send(ClientEnvelope& cmd)
    {
        commands.push_back(cmd);
        return send_ok ? ++next_sequence : 0;
    }
}

namespace jrc
{
    void party::invite(const std::string& name) { invites.push_back(name); }
    uint64_t guild::invite(const std::string& name)
    {
        guild_invites.push_back(name);
        return guild_sequence;
    }
    uint64_t trade::invite(const std::string& name)
    {
        trades.push_back(name);
        return trade_ok ? 1 : 0;
    }
    void messaging::compose_chat(const std::string& draft) { drafts.push_back(draft); }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void messaging::show_status(Text::Color, const std::string&) {}
    void Physics::move_object(PhysicsObject& object) const { object.normalize(); }
    // UINotice.cpp's quantity dialog links these; the menu never uses them.
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    const std::string& ItemData::get_name() const { return name; }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
}

namespace
{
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

    class ProbeMenu : public UIPlayerMenu
    {
    public:
        using UIPlayerMenu::UIPlayerMenu;
        using UIPlayerMenu::status;
        using UIPlayerMenu::fame_pending;
        using UINotice::content;
        using UINotice::frame;
        static constexpr uint16_t CLOSE_ID = CLOSE;

        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool shown(uint16_t id) const { return buttons.at(id)->is_active(); }
        bool enabled(uint16_t id) const { return buttons.at(id)->get_state() != Button::DISABLED; }

        // One press: a new press ID, down, then release.
        void tap(uint16_t id)
        {
            ++test_support::cursor_press_id;
            const auto at = center(area(id));
            send_cursor(true, at);
            send_cursor(false, at);
        }

        bool drew(const std::string& text) const
        {
            test_support::drawn_text.clear();
            test_support::text_positions.clear();
            draw(1.0f);
            return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
        }
    };

    constexpr UIPlayerMenu::Entry SHOWN[] = {UIPlayerMenu::INFO, UIPlayerMenu::FAME_UP, UIPlayerMenu::FAME_DOWN,
        UIPlayerMenu::WHISPER, UIPlayerMenu::PARTY, UIPlayerMenu::TRADE, UIPlayerMenu::REPORT, UIPlayerMenu::GUILD};
    constexpr UIPlayerMenu::Entry HIDDEN[] = {UIPlayerMenu::BUDDY};

    // Keeps the elements it is given, so a dialog the menu opens can be read.
    class KeepState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            commands.clear();
            invites.clear();
            trades.clear();
            trade_ok = true;
            drafts.clear();
            guild_invites.clear();
            guild_sequence = 1;
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field = TypedField{};
            field.active_ = true;
            field.owner_ = OWNER;
            viewport(640, 360);
        }
        ~Fixture() { viewport(800, 600); }
    };

    // A map object standing with its feet at position.
    struct Figure : MapObject
    {
        Figure(int32_t oid, Point<int16_t> position) : MapObject(oid, position) {}
        void draw(double, double, float) const override {}
    };

    void add(MapChars& chars, int32_t cid, Point<int16_t> feet) { chars.get_chars()->add(std::make_unique<Figure>(cid, feet)); }

    const ClientEnvelope& last() { return commands.back(); }
}

TEST_CASE("The click area covers the body above the feet and the name tag below them, edges included")
{
    MapChars chars;
    const Point<int16_t> feet(100, 200), none(0, 0);
    add(chars, TARGET, feet);
    const auto area = OtherChar::click_area(feet);
    CHECK(area.l() < feet.x());
    CHECK(area.r() > feet.x());
    CHECK(area.t() < feet.y() - 50);
    CHECK(area.b() > feet.y() + 10);

    for (const auto& hit : {feet, center(area), area.getlt(), area.getrb(), Point<int16_t>(area.l(), area.b()),
             Point<int16_t>(area.r(), area.t()), Point<int16_t>(feet.x(), static_cast<int16_t>(feet.y() + 12))})
    {
        CAPTURE(hit.x());
        CAPTURE(hit.y());
        CHECK(chars.find(hit, none) == TARGET);
    }
    for (const auto& miss : {Point<int16_t>(area.l() - 1, feet.y()), Point<int16_t>(area.r() + 1, feet.y()),
             Point<int16_t>(feet.x(), area.t() - 1), Point<int16_t>(feet.x(), area.b() + 1), Point<int16_t>(0, 0)})
    {
        CAPTURE(miss.x());
        CAPTURE(miss.y());
        CHECK(chars.find(miss, none) == 0);
    }
}

TEST_CASE("Hit tests follow the camera offset")
{
    MapChars chars;
    const Point<int16_t> feet(100, 200), view(-40, 25);
    add(chars, TARGET, feet);
    CHECK(chars.find(feet + view, view) == TARGET);
    CHECK(chars.find(feet, view) == 0);
    CHECK(chars.find(feet + view, {}) == 0);
}

TEST_CASE("Each character is found at its own body, a gap, a departed character and an empty map find none")
{
    MapChars chars;
    CHECK(chars.find({100, 200}, {}) == 0);

    add(chars, 10, {100, 200});
    add(chars, 11, {300, 200});
    CHECK(chars.find({100, 180}, {}) == 10);
    CHECK(chars.find({300, 180}, {}) == 11);
    CHECK(chars.find({200, 180}, {}) == 0);

    chars.get_chars()->get(10)->deactivate();
    CHECK(chars.find({100, 180}, {}) == 0);
    CHECK(chars.find({300, 180}, {}) == 11);

    chars.get_chars()->remove(11);
    CHECK(chars.find({300, 180}, {}) == 0);
}

TEST_CASE("The menu is titled with the name and shows eight entries, Add Buddy stays hidden")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    CHECK(menu.target() == TARGET);
    CHECK(menu.drew("Friend"));
    for (const auto entry : SHOWN)
    {
        CAPTURE(static_cast<int>(entry));
        CHECK(menu.shown(entry));
        CHECK(menu.enabled(entry));
    }
    for (const auto label : {"Info", "Fame Up", "Fame Down", "Whisper", "Party Invite", "Trade", "Report", "Guild Invite"})
        CHECK(menu.drew(label));
    for (const auto entry : HIDDEN)
    {
        CAPTURE(static_cast<int>(entry));
        CHECK_FALSE(menu.shown(entry));
        menu.tap(entry);
    }
    CHECK_FALSE(menu.drew("Add Buddy"));
    CHECK(commands.empty());
    CHECK(invites.empty());
    CHECK(trades.empty());
    CHECK(drafts.empty());
    CHECK(guild_invites.empty());
    CHECK(menu.is_active());
    CHECK(menu.status().empty());
}

TEST_CASE("Entries fill two columns inside the card at desktop and phone sizes, with the status line below")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        viewport(view.width, view.height, view.touch);
        ProbeMenu menu(TARGET, "Friend");
        const auto content = menu.content();
        CHECK(inside(menu.frame().card, content));
        int16_t bottom = 0;
        for (size_t i = 0; i < std::size(SHOWN); ++i)
        {
            CAPTURE(i);
            const auto bounds = menu.area(SHOWN[i]);
            CHECK(inside(content, bounds));
            CHECK(bounds.height() >= Constants::ui_pixels(view.touch ? 44 : 36));
            for (size_t other = 0; other < i; ++other) CHECK_FALSE(bounds.overlaps(menu.area(SHOWN[other])));
            bottom = std::max(bottom, bounds.b());
        }
        // Reading order: Info and Fame Up share the first row, Fame Down starts the second.
        CHECK(menu.area(UIPlayerMenu::FAME_UP).t() == menu.area(UIPlayerMenu::INFO).t());
        CHECK(menu.area(UIPlayerMenu::FAME_UP).l() > menu.area(UIPlayerMenu::INFO).r());
        CHECK(menu.area(UIPlayerMenu::FAME_DOWN).l() == menu.area(UIPlayerMenu::INFO).l());
        CHECK(menu.area(UIPlayerMenu::FAME_DOWN).t() > menu.area(UIPlayerMenu::INFO).b());
        CHECK(menu.area(UIPlayerMenu::PARTY).t() > menu.area(UIPlayerMenu::WHISPER).t());
        // Trade follows Party Invite on its row; Report starts the next, and Guild Invite follows it.
        CHECK(menu.area(UIPlayerMenu::TRADE).t() == menu.area(UIPlayerMenu::PARTY).t());
        CHECK(menu.area(UIPlayerMenu::TRADE).l() > menu.area(UIPlayerMenu::PARTY).r());
        CHECK(menu.area(UIPlayerMenu::REPORT).l() == menu.area(UIPlayerMenu::PARTY).l());
        CHECK(menu.area(UIPlayerMenu::REPORT).t() > menu.area(UIPlayerMenu::PARTY).b());
        CHECK(menu.area(UIPlayerMenu::GUILD).t() == menu.area(UIPlayerMenu::REPORT).t());
        CHECK(menu.area(UIPlayerMenu::GUILD).l() > menu.area(UIPlayerMenu::REPORT).r());

        menu.tap(UIPlayerMenu::FAME_UP);
        REQUIRE(menu.drew("Giving fame..."));
        const auto at = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Giving fame...");
        CHECK(test_support::text_positions[at - test_support::drawn_text.begin()].y() > bottom);
        TypedField::get().fame_ = 0;
    }
}

TEST_CASE("Fame Up and Fame Down send GiveFame once and disable both entries until the result")
{
    Fixture fixture;
    for (const bool raise : {true, false})
    {
        CAPTURE(raise);
        commands.clear();
        TypedField::get().fame_ = 0;
        ProbeMenu menu(TARGET, "Friend");
        menu.tap(raise ? UIPlayerMenu::FAME_UP : UIPlayerMenu::FAME_DOWN);
        REQUIRE(commands.size() == 1);
        CHECK(last().which_body == kitty_game_v1_ClientEnvelope_give_fame_tag);
        CHECK(last().body.give_fame.character_id == TARGET);
        CHECK(last().body.give_fame.raise == raise);
        CHECK(menu.fame_pending());
        CHECK(menu.status() == "Giving fame...");
        CHECK_FALSE(menu.enabled(UIPlayerMenu::FAME_UP));
        CHECK_FALSE(menu.enabled(UIPlayerMenu::FAME_DOWN));
        CHECK(menu.enabled(UIPlayerMenu::INFO));
        CHECK(menu.is_active());

        menu.tap(UIPlayerMenu::FAME_UP);
        menu.tap(UIPlayerMenu::FAME_DOWN);
        CHECK(commands.size() == 1);
    }
}

TEST_CASE("A fame result re-enables the entries and replaces the status line, an unasked result is ignored")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    menu.fame_answered("You raised their fame to 3.");
    CHECK(menu.status().empty());

    menu.tap(UIPlayerMenu::FAME_UP);
    menu.fame_answered("You can give fame once a day.");
    CHECK_FALSE(menu.fame_pending());
    CHECK(menu.status() == "You can give fame once a day.");
    CHECK(menu.drew("You can give fame once a day."));
    CHECK(menu.enabled(UIPlayerMenu::FAME_UP));
    CHECK(menu.enabled(UIPlayerMenu::FAME_DOWN));

    // The field clears its pending command on the result, so the player can try again.
    TypedField::get().fame_result({});
    menu.tap(UIPlayerMenu::FAME_DOWN);
    CHECK(commands.size() == 2);
    CHECK(menu.fame_pending());
}

TEST_CASE("An unsent fame command leaves the entries enabled with a note, and a retry can send")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    send_ok = false;
    menu.tap(UIPlayerMenu::FAME_UP);
    CHECK(commands.size() == 1);
    CHECK_FALSE(menu.fame_pending());
    CHECK(menu.status() == "Fame could not be sent.");
    CHECK(menu.enabled(UIPlayerMenu::FAME_UP));
    CHECK(TypedField::get().fame_ == 0);

    send_ok = true;
    menu.tap(UIPlayerMenu::FAME_UP);
    CHECK(commands.size() == 2);
    CHECK(menu.fame_pending());
}

TEST_CASE("Info requests the profile and closes, an unsent request stays open with a note")
{
    Fixture fixture;
    {
        ProbeMenu menu(TARGET, "Friend");
        send_ok = false;
        menu.tap(UIPlayerMenu::INFO);
        CHECK(menu.is_active());
        CHECK(menu.status() == "Character info could not be requested.");
        send_ok = true;
        menu.tap(UIPlayerMenu::INFO);
        CHECK_FALSE(menu.is_active());
    }
    REQUIRE(commands.size() == 2);
    CHECK(last().which_body == kitty_game_v1_ClientEnvelope_request_character_info_tag);
    CHECK(last().body.request_character_info.character_id == TARGET);
    CHECK(TypedField::get().info_ == next_sequence);
}

TEST_CASE("Whisper prefills /w with the name and Party Invite invites by name, both close without a field command")
{
    Fixture fixture;
    ProbeMenu whisper(TARGET, "Friend");
    whisper.tap(UIPlayerMenu::WHISPER);
    CHECK(drafts == std::vector<std::string>{"/w Friend "});
    CHECK_FALSE(whisper.is_active());

    ProbeMenu party(TARGET, "Friend");
    party.tap(UIPlayerMenu::PARTY);
    CHECK(invites == std::vector<std::string>{"Friend"});
    CHECK_FALSE(party.is_active());
    CHECK(commands.empty());
}

TEST_CASE("Guild Invite invites by name and closes; an unsent invitation stays open with a note")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    menu.tap(UIPlayerMenu::GUILD);
    CHECK(guild_invites == std::vector<std::string>{"Friend"});
    CHECK_FALSE(menu.is_active());

    guild_sequence = 0;
    ProbeMenu unsent(TARGET, "Friend");
    unsent.tap(UIPlayerMenu::GUILD);
    CHECK(guild_invites.size() == 2);
    CHECK(unsent.is_active());
    CHECK(unsent.status() == "The guild invitation could not be sent.");
    CHECK(unsent.drew("The guild invitation could not be sent."));

    // A retry that sends closes the menu.
    guild_sequence = 3;
    unsent.tap(UIPlayerMenu::GUILD);
    CHECK_FALSE(unsent.is_active());
    CHECK(invites.empty());
    CHECK(commands.empty());
}

TEST_CASE("Trade invites by name and closes, an unsent invite keeps the menu open with a refusal")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    menu.tap(UIPlayerMenu::TRADE);
    CHECK(trades == std::vector<std::string>{"Friend"});
    CHECK_FALSE(menu.is_active());
    CHECK(commands.empty());

    trade_ok = false;
    ProbeMenu unsent(TARGET, "Friend");
    unsent.tap(UIPlayerMenu::TRADE);
    CHECK(trades.size() == 2);
    CHECK(unsent.is_active());
    CHECK(unsent.status() == "The trade invitation could not be sent.");
    CHECK(unsent.drew("The trade invitation could not be sent."));
    CHECK(unsent.enabled(UIPlayerMenu::TRADE));
}

TEST_CASE("Report closes the menu and opens the report dialog for the name without sending")
{
    Fixture fixture;
    UI::get().state = std::make_unique<KeepState>();
    ProbeMenu menu(TARGET, "Friend");
    menu.tap(UIPlayerMenu::REPORT);
    CHECK_FALSE(menu.is_active());
    auto dialog = UI::get().get_element<UIReport>();
    REQUIRE(dialog);
    CHECK(dialog->is_active());
    CHECK(dialog->target() == "Friend");
    CHECK(commands.empty());
    UI::get().state = std::make_unique<UIStateNull>();
}

TEST_CASE("Close and Escape dismiss the menu without sending, other keys and releases do nothing")
{
    Fixture fixture;
    ProbeMenu menu(TARGET, "Friend");
    menu.send_key(KeyAction::RETURN, true, false);
    menu.send_key(0, false, true);
    CHECK(menu.is_active());
    menu.send_key(0, true, true);
    CHECK_FALSE(menu.is_active());

    ProbeMenu closed(TARGET, "Friend");
    closed.tap(ProbeMenu::CLOSE_ID);
    CHECK_FALSE(closed.is_active());
    CHECK(commands.empty());
    CHECK(invites.empty());
    CHECK(drafts.empty());
}

TEST_CASE("The field sends GiveFame only while active, to another positive ID, one at a time")
{
    Fixture fixture;
    auto& field = TypedField::get();
    CHECK_FALSE(field.give_fame(OWNER, true));
    CHECK_FALSE(field.give_fame(0, true));
    CHECK_FALSE(field.give_fame(-5, false));
    CHECK(commands.empty());

    REQUIRE(field.give_fame(TARGET, false));
    CHECK(field.fame_ == 1);
    CHECK_FALSE(field.give_fame(TARGET + 1, true));
    CHECK(commands.size() == 1);

    field.fame_result({});
    CHECK(field.fame_ == 0);
    field.active_ = false;
    CHECK_FALSE(field.give_fame(TARGET, true));
    CHECK(commands.size() == 1);
}

TEST_CASE("The field sends RequestCharacterInfo while active for a positive ID, a newer request replaces the pending one")
{
    Fixture fixture;
    auto& field = TypedField::get();
    CHECK_FALSE(field.request_character_info(0));
    CHECK_FALSE(field.request_character_info(-1));
    CHECK(commands.empty());

    CHECK(field.request_character_info(OWNER));
    CHECK(field.request_character_info(TARGET));
    REQUIRE(commands.size() == 2);
    CHECK(commands[0].body.request_character_info.character_id == OWNER);
    CHECK(field.info_ == 2);

    field.character_info({});
    CHECK(field.info_ == 0);
    send_ok = false;
    CHECK_FALSE(field.request_character_info(TARGET));
    CHECK(field.info_ == 0);
    field.active_ = false;
    CHECK_FALSE(field.request_character_info(TARGET));
    CHECK(commands.size() == 3);
}

TEST_CASE("Every fame outcome has its own text, accepted names the direction and new fame, unknown reads as unavailable")
{
    const kitty_game_v1_FameOutcome refusals[] = {kitty_game_v1_FameOutcome_FAME_OUTCOME_ABSENT,
        kitty_game_v1_FameOutcome_FAME_OUTCOME_INVALID_TARGET, kitty_game_v1_FameOutcome_FAME_OUTCOME_LEVEL_TOO_LOW,
        kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_TODAY, kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_THIS_MONTH,
        kitty_game_v1_FameOutcome_FAME_OUTCOME_UNAVAILABLE};
    std::set<std::string> texts;
    for (const auto outcome : refusals)
    {
        kitty_game_v1_FameResult result{};
        result.outcome = outcome;
        texts.insert(player_info::fame_text(result));
    }
    CHECK(texts.size() == std::size(refusals));

    kitty_game_v1_FameResult result{};
    result.outcome = kitty_game_v1_FameOutcome_FAME_OUTCOME_ACCEPTED;
    result.raise = true;
    result.fame = 13;
    CHECK(player_info::fame_text(result) == "You raised their fame to 13.");
    result.raise = false;
    result.fame = -2;
    CHECK(player_info::fame_text(result) == "You dropped their fame to -2.");
    CHECK(texts.count(player_info::fame_text(result)) == 0);

    result.outcome = kitty_game_v1_FameOutcome_FAME_OUTCOME_LEVEL_TOO_LOW;
    CHECK(player_info::fame_text(result) == "You must be level 15 to give fame.");
    result.outcome = kitty_game_v1_FameOutcome_FAME_OUTCOME_UNAVAILABLE;
    const auto unavailable = player_info::fame_text(result);
    result.outcome = kitty_game_v1_FameOutcome_FAME_OUTCOME_UNSPECIFIED;
    CHECK(player_info::fame_text(result) == unavailable);
    result.outcome = static_cast<kitty_game_v1_FameOutcome>(99);
    CHECK(player_info::fame_text(result) == unavailable);
}
