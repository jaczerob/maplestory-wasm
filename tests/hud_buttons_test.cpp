#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Constants.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIHudButtons.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace jrc;

namespace
{
    std::vector<KeyAction::Id> menu_actions;

    struct Fixture
    {
        Fixture() { test_support::HudFixture::reset(); menu_actions.clear(); }
        ~Fixture() { Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT); }
    };

    void screen(int16_t width, int16_t height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    // Presses with a fresh press id, as one click.
    void click(UIHudButtons& buttons, Point<int16_t> at)
    {
        ++test_support::cursor_press_id;
        buttons.send_cursor(true, at);
        buttons.send_cursor(false, at);
    }

    bool drew(const Color& color)
    {
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
            return draw.color.r() == color.r() && draw.color.g() == color.g() && draw.color.b() == color.b();
        });
    }

    bool drawn_with(UIHudButtons& buttons, const Color& color)
    {
        test_support::rgba_draws.clear();
        buttons.draw(1.0f);
        return drew(color);
    }
}

namespace jrc
{
    void UI::send_menu(KeyAction::Id action) { menu_actions.push_back(action); }
}

TEST_CASE("Icon buttons are round targets of at least 44 CSS px that dispatch their action once")
{
    Fixture fixture;
    const KeyAction::Id expected[] = {KeyAction::MAINMENU, KeyAction::INVENTORY, KeyAction::QUESTLOG,
        KeyAction::CASHSHOP};
    for (const bool touch : {false, true})
    {
        screen(568, 320, touch);
        UIHudButtons buttons;
        const auto layout = UnifiedHudLayout::current();
        for (size_t i = 0; i < layout.icon_buttons.size(); ++i)
        {
            const auto area = layout.icon_buttons[i];
            CHECK(area.width() >= Constants::hud_pixels(44));
            CHECK(area.height() >= Constants::hud_pixels(44));
            CHECK(buttons.is_in_range(center(area)));
            menu_actions.clear();
            click(buttons, center(area));
            CHECK(menu_actions == std::vector<KeyAction::Id>{expected[i]});

            // The corners of the target hit too, not just the icon art.
            menu_actions.clear();
            click(buttons, {static_cast<int16_t>(area.l() + 1), static_cast<int16_t>(area.t() + 1)});
            CHECK(menu_actions.size() == 1);
        }
    }
}

TEST_CASE("Each icon button draws its own glyph inside its circle")
{
    using UIIcons::Glyph;
    Fixture fixture;
    const Glyph expected[] = {Glyph::MENU, Glyph::INVENTORY, Glyph::QUESTS, Glyph::CASH_SHOP};
    for (const bool touch : {false, true})
    {
        screen(touch ? 568 : 1280, touch ? 320 : 800, touch);
        UIHudButtons buttons;
        const auto layout = UnifiedHudLayout::current();
        test_support::rgba_draws.clear();
        buttons.draw(1.0f);
        for (size_t i = 0; i < layout.icon_buttons.size(); ++i)
        {
            CAPTURE(i);
            CHECK(test_support::drew_glyph(expected[i], layout.icon_buttons[i]));
            CHECK_FALSE(test_support::drew_glyph(expected[(i + 1) % 4], layout.icon_buttons[i]));
        }
    }
}

TEST_CASE("A held press dispatches once and presses outside every button dispatch nothing")
{
    Fixture fixture;
    screen(1280, 720, false);
    UIHudButtons buttons;
    const auto layout = UnifiedHudLayout::current();
    const auto menu = center(layout.icon_buttons[UnifiedHudLayout::MENU]);

    ++test_support::cursor_press_id;
    buttons.send_cursor(true, menu);
    buttons.send_cursor(true, menu);
    buttons.send_cursor(true, menu);
    CHECK(menu_actions.size() == 1);
    buttons.send_cursor(false, menu);

    const auto first = layout.icon_buttons[0];
    const auto second = layout.icon_buttons[1];
    const Point<int16_t> gap{static_cast<int16_t>((first.r() + second.l()) / 2), center(first).y()};
    const Point<int16_t> away{center(layout.map_row).x(), center(layout.map_row).y()};
    menu_actions.clear();
    for (const auto point : {gap, away, Point<int16_t>{0, 0}})
    {
        CHECK_FALSE(buttons.is_in_range(point));
        click(buttons, point);
    }
    CHECK(menu_actions.empty());
}

TEST_CASE("Buttons show hover and pressed states and return to normal")
{
    Fixture fixture;
    screen(1280, 720, false);
    UIHudButtons buttons;
    const auto layout = UnifiedHudLayout::current();
    const auto at = center(layout.icon_buttons[UnifiedHudLayout::INVENTORY]);
    const auto away = Point<int16_t>{0, 0};

    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_STRONG));
    buttons.send_cursor(false, at);
    CHECK(drawn_with(buttons, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_STRONG));

    ++test_support::cursor_press_id;
    buttons.send_cursor(true, at);
    CHECK(drawn_with(buttons, UIStyle::HUD_STRONG));
    buttons.send_cursor(false, at);
    CHECK(drawn_with(buttons, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_STRONG));

    buttons.send_cursor(false, away);
    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_FILL));

    ++test_support::cursor_press_id;
    buttons.send_cursor(true, at);
    CHECK(drawn_with(buttons, UIStyle::HUD_STRONG));
    buttons.remove_cursor(false, away);
    CHECK_FALSE(drawn_with(buttons, UIStyle::HUD_STRONG));
}

TEST_CASE("Buttons follow the layout and vanish when it has no room")
{
    Fixture fixture;
    screen(1280, 720, false);
    UIHudButtons buttons;
    const auto menu = UnifiedHudLayout::current().icon_buttons[UnifiedHudLayout::MENU];
    CHECK(buttons.is_in_range(center(menu)));
    CHECK(drawn_with(buttons, UIStyle::SHADOW));

    screen(568, 320, true);
    buttons.update_screen(568, 320);
    const auto moved = UnifiedHudLayout::current().icon_buttons[UnifiedHudLayout::MENU];
    CHECK(moved != menu);
    CHECK(buttons.is_in_range(center(moved)));
    CHECK_FALSE(buttons.is_in_range(center(menu)));

    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    buttons.update();
    CHECK_FALSE(buttons.is_in_range(center(moved)));
    CHECK_FALSE(drawn_with(buttons, UIStyle::SHADOW));
    click(buttons, center(moved));
    CHECK(menu_actions.empty());
}

TEST_CASE("The icon row draws only its glyphs, without key chips, on desktop and touch")
{
    Fixture fixture;
    for (const bool touch : {false, true})
    {
        CAPTURE(touch);
        screen(1280, 800, touch);
        UIHudButtons buttons;
        test_support::rgba_draws.clear();
        test_support::drawn_text.clear();
        buttons.draw(1.0f);
        CHECK(test_support::drawn_text.empty());
        const auto layout = UnifiedHudLayout::current();
        for (const auto& draw : test_support::rgba_draws)
        {
            // Chips were opaque HUD_FILL plates; the glyphs draw white with a dark shadow.
            CHECK_FALSE((draw.color.a() > 0.85f && draw.color.r() == UIStyle::HUD_FILL.r() &&
                draw.color.g() == UIStyle::HUD_FILL.g()));
            CHECK(std::any_of(layout.icon_buttons.begin(), layout.icon_buttons.end(),
                [&](const auto& area) { return area.contains(draw.bounds.getlt()); }));
        }
        CHECK_FALSE(test_support::rgba_draws.empty());
    }
}
