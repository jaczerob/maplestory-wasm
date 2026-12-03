#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIAutoBattleButton.h"
#include "client/IO/UITypes/UIPartyButton.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/Party.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace jrc;

namespace
{
    using Rect = Rectangle<int16_t>;

    // Party seam calls: "create" or "leave".
    std::vector<std::string> party_calls;
    std::vector<KeyAction::Id> menus;

    struct Fixture
    {
        Fixture()
        {
            test_support::HudFixture::reset();
            party_calls.clear();
            menus.clear();
        }
        ~Fixture() { Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT); }
    };

    void screen(int16_t width, int16_t height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    Point<int16_t> center(const Rect& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rect& outer, const Rect& rect)
    {
        return !rect.empty() && rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() &&
            rect.b() <= outer.b();
    }

    // One click with a fresh press id; returns whether the element claimed it.
    bool click(UIElement& element, Point<int16_t> at)
    {
        ++test_support::cursor_press_id;
        const bool handled = element.send_cursor(true, at).handled;
        element.send_cursor(false, at);
        return handled;
    }

    bool drawn(const std::string& text)
    {
        return std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) > 0;
    }

    // The button always reads AUTO over BATTLE; only its colours show on or off.
    bool labelled()
    {
        return drawn("AUTO") && drawn("BATTLE") && !drawn("On") && !drawn("Off");
    }

    void redraw(const UIElement& element)
    {
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        test_support::text_scales.clear();
        test_support::rgba_draws.clear();
        element.draw(1.0f);
    }

    bool drawn_over(const Rect& bounds, const Color& color)
    {
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
            return draw.bounds == bounds && draw.color.r() == color.r() && draw.color.g() == color.g() &&
                draw.color.b() == color.b();
        });
    }

    // A fake auto-battle that turns on only when allowed, as Stage::toggle_autobattle does.
    struct AutoBattle
    {
        bool on = false;
        bool allowed = true;
        std::vector<std::string> toasts;

        UIAutoBattleButton button()
        {
            return UIAutoBattleButton([this]() { return on; }, [this]() { return on = !on && allowed; },
                [this](const std::string& message) { toasts.push_back(message); });
        }
    };
}

namespace jrc
{
    void party::create() { party_calls.push_back("create"); }
    void party::leave() { party_calls.push_back("leave"); }
    void UI::send_menu(KeyAction::Id action) { menus.push_back(action); }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
}

TEST_CASE("The party menu offers Create when solo and Party, Invite, Leave in a party")
{
    CHECK((UIPartyButton::items(false) == std::vector<UIPartyButton::Item>{UIPartyButton::CREATE}));
    CHECK((UIPartyButton::items(true) == std::vector<UIPartyButton::Item>{UIPartyButton::PARTY, UIPartyButton::INVITE,
        UIPartyButton::LEAVE}));
    CHECK(UIPartyButton::items(true).size() == UnifiedHudLayout::PARTY_MENU_ROWS);
}

TEST_CASE("The party button opens its menu, solo it draws only Create, which sends one create request")
{
    Fixture fixture;
    screen(1280, 720, false);
    UIPartyButton party([]() { return false; });
    const auto layout = UnifiedHudLayout::current();
    CHECK(party.is_in_range(center(layout.party_button)));
    CHECK_FALSE(party.is_in_range(center(party.item_bounds(0))));
    redraw(party);
    CHECK(drawn_over(UIIcons::centered_square(layout.party_button, Constants::hud_pixels(40)), UIStyle::PARTY));
    CHECK(layout.party_face == UIIcons::centered_square(layout.party_button, Constants::hud_pixels(40)));
    CHECK_FALSE(drawn("Create"));

    CHECK(click(party, center(layout.party_button)));
    REQUIRE(party.is_menu_open());
    redraw(party);
    CHECK(drawn("Create"));
    for (const auto* label : {"Party", "Invite", "Leave"}) CHECK_FALSE(drawn(label));
    CHECK(party.is_in_range(center(party.item_bounds(0))));
    // Rows past the shown items fall through.
    CHECK_FALSE(party.is_in_range(center(party.item_bounds(1))));
    CHECK_FALSE(click(party, center(party.item_bounds(1))));

    CHECK(click(party, center(party.item_bounds(0))));
    CHECK_FALSE(party.is_menu_open());
    CHECK(party_calls == std::vector<std::string>{"create"});
    CHECK(menus.empty());
}

TEST_CASE("In a party the menu draws Party, Invite, Leave - the first two open the Party window, Leave leaves")
{
    Fixture fixture;
    screen(1280, 720, false);
    bool in_party = true;
    UIPartyButton party([&]() { return in_party; });
    const auto layout = UnifiedHudLayout::current();
    CHECK(click(party, center(layout.party_button)));
    redraw(party);
    for (const auto* label : {"Party", "Invite", "Leave"}) CHECK(drawn(label));
    CHECK_FALSE(drawn("Create"));
    for (size_t i = 0; i < 3; ++i)
    {
        CAPTURE(i);
        CHECK(inside(layout.party_menu, party.item_bounds(i)));
        if (i > 0) CHECK(party.item_bounds(i).t() > party.item_bounds(i - 1).b());
    }

    CHECK(click(party, center(party.item_bounds(0))));
    CHECK(click(party, center(layout.party_button)));
    CHECK(click(party, center(party.item_bounds(1))));
    CHECK((menus == std::vector<KeyAction::Id>{KeyAction::PARTY, KeyAction::PARTY}));
    CHECK(party_calls.empty());

    CHECK(click(party, center(layout.party_button)));
    CHECK(click(party, center(party.item_bounds(2))));
    CHECK(party_calls == std::vector<std::string>{"leave"});

    // Leaving the party while the menu is open shows Create in place of the three.
    CHECK(click(party, center(layout.party_button)));
    in_party = false;
    redraw(party);
    CHECK(drawn("Create"));
    CHECK_FALSE(drawn("Leave"));
}

TEST_CASE("The party button toggles its menu and a press elsewhere closes it")
{
    Fixture fixture;
    screen(1280, 720, false);
    UIPartyButton party([]() { return true; });
    const auto button = UnifiedHudLayout::current().party_button;
    CHECK(click(party, center(button)));
    CHECK(party.is_menu_open());
    CHECK(click(party, center(button)));
    CHECK_FALSE(party.is_menu_open());

    CHECK(click(party, center(button)));
    // Hovering elsewhere keeps it; a press elsewhere closes it and sends nothing.
    party.remove_cursor(false, {1, 1});
    CHECK(party.is_menu_open());
    party.remove_cursor(true, {1, 1});
    CHECK_FALSE(party.is_menu_open());
    CHECK_FALSE(click(party, {1, 1}));
    CHECK(party_calls.empty());
    CHECK(menus.empty());
}

TEST_CASE("Auto-battle turns on with an ORANGE ring under a constant label, and a second press turns it off quietly")
{
    Fixture fixture;
    screen(1280, 720, false);
    AutoBattle autobattle;
    auto button = autobattle.button();
    const auto layout = UnifiedHudLayout::current();
    redraw(button);
    CHECK(labelled());
    CHECK(drawn_over(layout.autobattle, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_over(layout.autobattle, UIStyle::ORANGE));

    CHECK(click(button, center(layout.autobattle)));
    CHECK(autobattle.on);
    redraw(button);
    CHECK(labelled());
    CHECK(drawn_over(layout.autobattle, UIStyle::ORANGE));
    CHECK(autobattle.toasts.empty());

    // Only the button is the target; a second press on it turns auto-battle off.
    CHECK_FALSE(button.is_in_range({static_cast<int16_t>(layout.autobattle.r() + 1), layout.autobattle.b()}));
    CHECK(click(button, center(layout.autobattle)));
    CHECK_FALSE(autobattle.on);
    CHECK(autobattle.toasts.empty());
    redraw(button);
    CHECK(labelled());
}

TEST_CASE("The AUTO over BATTLE lettering scales with the button and stays inside it")
{
    Fixture fixture;
    float desktop_scale = 0;
    int16_t desktop_width = 0;
    for (const bool touch : {false, true})
    {
        CAPTURE(touch);
        screen(1280, 720, touch);
        AutoBattle autobattle;
        auto button = autobattle.button();
        const auto circle = UnifiedHudLayout::current().autobattle_face;
        CHECK(circle.width() == circle.height());
        redraw(button);
        REQUIRE(test_support::drawn_text == std::vector<std::string>{"AUTO", "BATTLE"});
        // The double's glyph box is 6 px per character by 12 px from the draw point.
        std::vector<Rect> boxes;
        for (size_t i = 0; i < 2; ++i)
        {
            const auto at = test_support::text_positions[i];
            const float scale = test_support::text_scales[i];
            CHECK(scale > 0);
            boxes.emplace_back(at.x(), static_cast<int16_t>(at.x() + test_support::drawn_text[i].size() * 6 * scale),
                at.y(), static_cast<int16_t>(at.y() + 12 * scale));
            CHECK(circle.contains(boxes[i].getlt()));
            CHECK(circle.contains(boxes[i].getrb()));
            CHECK(std::abs(boxes[i].get_horizontal().center() - circle.get_horizontal().center()) <= 1);
        }
        CHECK(boxes[0].b() <= boxes[1].t());
        CHECK(test_support::text_scales[0] == doctest::Approx(test_support::text_scales[1]));
        // The lettering follows the circle: touch's 32 px face is smaller than desktop's 44 px button at 80 %.
        if (touch)
        {
            CHECK(circle.width() < desktop_width);
            CHECK(test_support::text_scales[1] < desktop_scale);
        }
        else
        {
            desktop_scale = test_support::text_scales[1];
            desktop_width = circle.width();
        }
    }
}

TEST_CASE("A rejected auto-battle toggle stays off and shows the failure as a toast")
{
    Fixture fixture;
    screen(568, 320, true);
    AutoBattle autobattle;
    autobattle.allowed = false;
    auto button = autobattle.button();
    const auto layout = UnifiedHudLayout::current();
    CHECK(click(button, center(layout.autobattle)));
    CHECK_FALSE(autobattle.on);
    CHECK((autobattle.toasts == std::vector<std::string>{UIAutoBattleButton::REJECTED}));
    CHECK(std::string(UIAutoBattleButton::REJECTED) ==
        "Auto-battle disabled (requires a living character on a ground map).");
    redraw(button);
    CHECK(labelled());
    CHECK_FALSE(drawn_over(layout.autobattle, UIStyle::ORANGE));
    // Presses outside the button do nothing.
    CHECK_FALSE(click(button, {1, 1}));
    CHECK(autobattle.toasts.size() == 1);
}

TEST_CASE("Manual input stopping auto-battle turns the button off without a toast")
{
    Fixture fixture;
    screen(1920, 1080, false);
    AutoBattle autobattle;
    auto button = autobattle.button();
    const auto layout = UnifiedHudLayout::current();
    CHECK(click(button, center(layout.autobattle)));
    REQUIRE(autobattle.on);
    autobattle.on = false;
    button.update();
    redraw(button);
    CHECK(labelled());
    CHECK_FALSE(drawn_over(layout.autobattle, UIStyle::ORANGE));
    CHECK(autobattle.toasts.empty());

    // The next press turns it on again.
    CHECK(click(button, center(layout.autobattle)));
    CHECK(autobattle.on);
}

TEST_CASE("Party and auto-battle targets match their layout rects and stay clear of the other HUD controls")
{
    Fixture fixture;
    struct Size { int16_t width, height; bool touch; };
    for (const auto size : {Size{568, 320, true}, Size{1280, 720, false}, Size{1920, 1080, false},
         Size{1280, 720, true}, Size{1920, 1080, true}})
    {
        CAPTURE(size.width);
        CAPTURE(size.touch);
        screen(size.width, size.height, size.touch);
        const auto layout = UnifiedHudLayout::current();
        UIPartyButton party([]() { return true; });
        AutoBattle autobattle;
        auto button = autobattle.button();
        CHECK(party.is_in_range(center(layout.party_button)));
        CHECK(button.is_in_range(center(layout.autobattle)));
        const auto target = Constants::ui_pixels(44);
        if (size.touch)
        {
            // MSM-sized faces (party 25, auto-battle 32) in hit boxes grown past them.
            CHECK(layout.party_face.width() == Constants::ui_pixels(25));
            CHECK(layout.autobattle_face.width() == Constants::ui_pixels(32));
            CHECK(layout.party_button.width() > layout.party_face.width());
            CHECK(layout.autobattle.width() > layout.autobattle_face.width());
            CHECK(party.is_in_range({layout.party_button.l(), layout.party_button.t()}));
            CHECK(button.is_in_range({layout.autobattle.l(), layout.autobattle.t()}));
        }

        std::vector<Rect> others{layout.status, layout.quest, layout.map_row, layout.chat, layout.exp_label,
            layout.joystick, layout.attack, layout.jump, layout.talk, layout.page_button,
            layout.page_dots, layout.action_prev, layout.action_next};
        others.insert(others.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        others.insert(others.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        others.insert(others.end(), layout.items.begin(), layout.items.begin() + layout.item_count);
        if (!size.touch) others.insert(others.end(), layout.action_cells.begin(), layout.action_cells.end());
        const std::vector<Rect> ours{layout.party_button, layout.autobattle};
        for (size_t i = 0; i < ours.size(); ++i)
        {
            CAPTURE(i);
            CHECK(inside(Constants::usable_ui(), ours[i]));
            for (const auto& other : others) CHECK_FALSE(ours[i].overlaps(other));
            for (size_t j = i + 1; j < ours.size(); ++j) CHECK_FALSE(ours[i].overlaps(ours[j]));
        }

        // The open menu is a popover over the playfield: stacked rows on screen, clear of the top-right controls.
        click(party, center(layout.party_button));
        REQUIRE(party.is_menu_open());
        for (size_t i = 0; i < UnifiedHudLayout::PARTY_MENU_ROWS; ++i)
        {
            CAPTURE(i);
            const auto row = party.item_bounds(i);
            CHECK(inside(Constants::usable_ui(), row));
            CHECK(row.height() >= (size.touch ? target : Constants::hud_pixels(32)));
            CHECK(row.width() == Constants::hud_pixels(120));
            CHECK(row.r() < layout.party_button.l());
            CHECK_FALSE(row.overlaps(layout.map_row));
            for (const auto& icon : layout.icon_buttons) CHECK_FALSE(row.overlaps(icon));
            if (i > 0) CHECK_FALSE(row.overlaps(party.item_bounds(i - 1)));
        }
    }
}

TEST_CASE("Touch draws the party and auto-battle circles at their MSM faces, not their larger targets")
{
    Fixture fixture;
    screen(844, 390, true);
    const auto layout = UnifiedHudLayout::current();
    UIPartyButton party([]() { return false; });
    redraw(party);
    CHECK(drawn_over(layout.party_face, UIStyle::PARTY));
    CHECK_FALSE(drawn_over(layout.party_button, UIStyle::PARTY));
    CHECK(test_support::drew_glyph(UIIcons::Glyph::PARTY, layout.party_face));

    AutoBattle autobattle;
    auto button = autobattle.button();
    redraw(button);
    CHECK(drawn_over(layout.autobattle_face, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_over(layout.autobattle, UIStyle::HUD_FILL));
    // The grown corner of the target still toggles it.
    CHECK(click(button, {static_cast<int16_t>(layout.autobattle.l() + 1), static_cast<int16_t>(layout.autobattle.t() + 1)}));
    CHECK(autobattle.on);
    redraw(button);
    CHECK(drawn_over(layout.autobattle_face, UIStyle::ORANGE));
}