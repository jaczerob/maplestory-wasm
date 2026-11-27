#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Character/ExpTable.h"
#include "client/Constants.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIPlayerStatus.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace jrc;

namespace
{
    CharStats make_stats(const std::string& name)
    {
        StatsEntry entry{};
        entry.name = name;
        entry.stats[Maplestat::LEVEL] = 10;
        entry.stats[Maplestat::MAXHP] = 100;
        entry.stats[Maplestat::MAXMP] = 100;
        entry.stats[Maplestat::HP] = 100;
        entry.stats[Maplestat::MP] = 100;
        return CharStats(entry);
    }

    bool drawn(const std::string& text)
    {
        return std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) !=
            test_support::drawn_text.end();
    }

    bool same_rgb(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b();
    }

    // Bounds of every draw in color, or an empty rect.
    Rectangle<int16_t> extent_of(const Color& color)
    {
        Rectangle<int16_t> found;
        bool any = false;
        for (const auto& draw : test_support::rgba_draws)
        {
            if (!same_rgb(draw.color, color)) continue;
            found = any ? Rectangle<int16_t>(std::min(found.l(), draw.bounds.l()), std::max(found.r(), draw.bounds.r()),
                std::min(found.t(), draw.bounds.t()), std::max(found.b(), draw.bounds.b())) : draw.bounds;
            any = true;
        }
        return found;
    }

    void desktop(int16_t width, int16_t height)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, false, false);
    }

    void redraw(UIPlayerStatus& status)
    {
        status.update();
        test_support::rgba_draws.clear();
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        status.draw(1.0f);
    }

    int16_t filled(const Rectangle<int16_t>& bar, float fraction)
    {
        return static_cast<int16_t>(std::lround(fraction * bar.width()));
    }

    // Draw position of the first drawn text equal to label.
    Point<int16_t> drawn_at(const std::string& label)
    {
        const auto found = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), label);
        REQUIRE(found != test_support::drawn_text.end());
        return test_support::text_positions[found - test_support::drawn_text.begin()];
    }
}

TEST_CASE("Player status fills the layout status and EXP rects with readable values")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    CharStats stats = make_stats("Status");
    UIPlayerStatus status(stats);
    const auto layout = UnifiedHudLayout::current();
    CHECK(status.panel_bounds() == layout.status);
    CHECK(status.is_in_range({layout.status.get_horizontal().center(), layout.status.get_vertical().center()}));
    CHECK_FALSE(status.is_in_range({layout.exp.l(), layout.exp.t()}));

    status.draw(1.0f);
    // Shadowed text draws twice: the shadow, then the text.
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "100") == 4);
    CHECK(drawn("Lv"));
    CHECK(drawn("10"));
    CHECK(drawn("Status"));
    CHECK(drawn("EXP 0.00%  Ch. 1"));

    stats.set_stat(Maplestat::HP, 1204);
    stats.set_stat(Maplestat::MP, 0);
    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    redraw(status);
    CHECK(drawn("1,204"));
    CHECK(drawn("0"));
    CHECK(drawn(std::to_string(ExpTable::LEVELCAP)));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Long names are shortened to the name rect and the panel follows resizes")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(24, 0, 556, 320, true, false);
    const std::string name(60, 'N');
    CharStats stats = make_stats(name);
    UIPlayerStatus status(stats);
    status.draw(1.0f);
    CHECK_FALSE(drawn(name));
    const auto shortened = std::find_if(test_support::drawn_text.begin(), test_support::drawn_text.end(),
        [](const std::string& text) { return text.size() > 3 && text.compare(text.size() - 3, 3, "...") == 0; });
    REQUIRE(shortened != test_support::drawn_text.end());
    CHECK(static_cast<int>(shortened->size()) * 6 <= UnifiedHudLayout::current().name.width());

    desktop(1280, 720);
    status.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(status.panel_bounds() == UnifiedHudLayout::current().status);

    // A software keyboard leaves no room: nothing but EXP draws.
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    redraw(status);
    CHECK(status.panel_bounds().width() == 0);
    CHECK_FALSE(drawn("Lv"));
    CHECK_FALSE(drawn("100"));
    CHECK(extent_of(UIStyle::BADGE).width() == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("HP, MP and EXP bars fill in proportion to their values")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    const auto layout = UnifiedHudLayout::current();
    CharStats stats = make_stats("Bars");
    stats.set_stat(Maplestat::HP, 50);
    stats.set_stat(Maplestat::MP, 25);
    stats.set_exp(ExpTable::values[10] / 2);
    UIPlayerStatus status(stats);
    redraw(status);
    CHECK(extent_of(UIStyle::HP) == Rectangle<int16_t>(layout.hp_bar.l(),
        static_cast<int16_t>(layout.hp_bar.l() + filled(layout.hp_bar, 0.5f)), layout.hp_bar.t(), layout.hp_bar.b()));
    CHECK(extent_of(UIStyle::MP).width() == filled(layout.mp_bar, 0.25f));
    CHECK(extent_of(UIStyle::EXP).width() == filled(layout.exp, 0.5f));
    CHECK(extent_of(UIStyle::EXP).height() == layout.exp.height());
    CHECK(drawn("50"));
    CHECK(drawn("25"));
    CHECK(drawn("EXP 50.00%  Ch. 1"));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Bars are empty at zero, full at the maximum, and clamped beyond it")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    const auto layout = UnifiedHudLayout::current();
    CharStats stats = make_stats("Limits");
    UIPlayerStatus status(stats);

    stats.set_stat(Maplestat::HP, 0);
    stats.set_stat(Maplestat::MP, 0);
    redraw(status);
    CHECK(extent_of(UIStyle::HP).width() == 0);
    CHECK(extent_of(UIStyle::MP).width() == 0);
    CHECK(extent_of(UIStyle::EXP).width() == 0);

    stats.set_stat(Maplestat::HP, 100);
    stats.set_stat(Maplestat::MP, 30000);
    redraw(status);
    CHECK(extent_of(UIStyle::HP).width() == layout.hp_bar.width());
    CHECK(extent_of(UIStyle::MP).width() == layout.mp_bar.width());

    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    redraw(status);
    CHECK(extent_of(UIStyle::HP).width() == 0);
    CHECK(extent_of(UIStyle::MP).width() == 0);

    stats.set_exp(ExpTable::values[10] * 2);
    redraw(status);
    CHECK(extent_of(UIStyle::EXP).width() == layout.exp.width());
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    redraw(status);
    CHECK(extent_of(UIStyle::EXP).width() == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The level badge is a gold-edged shield with Lv over the level at every surface")
{
    test_support::HudFixture hud;
    CharStats stats = make_stats("Badge");
    stats.set_stat(Maplestat::HP, 75);
    UIPlayerStatus status(stats);
    struct Screen { int16_t width; int16_t height; bool touch; };
    for (const auto screen : {Screen{1280, 800, false}, Screen{1280, 720, false}, Screen{1920, 1080, false},
         Screen{2560, 1440, false}, Screen{568, 320, true}})
    {
        CAPTURE(screen.width);
        Constants::set_viewport_metrics(screen.width, screen.height, 1);
        Constants::set_usable_ui(0, 0, screen.width, screen.height, screen.touch, false);
        const auto layout = UnifiedHudLayout::current();
        redraw(status);
        CHECK(extent_of(UIStyle::BADGE) == layout.badge);
        CHECK(extent_of(UIStyle::BADGE_EDGE) == layout.badge);

        // The double's text is 6 px per character with a 12 px glyph box from its draw point.
        const auto lv = drawn_at("Lv"), level = drawn_at("10");
        CHECK(lv.y() < level.y());
        CHECK(layout.badge.contains(lv));
        CHECK(layout.badge.contains(level + Point<int16_t>(0, 12)));
        CHECK(std::abs(lv.x() + 6 - layout.badge.get_horizontal().center()) <= 1);

        // Values sit at each bar's right end, centred on the bar; the first draw is the shadow.
        for (const auto& row : {std::pair{std::string("75"), layout.hp_bar},
             std::pair{std::string("100"), layout.mp_bar}})
        {
            const auto& label = row.first;
            const auto& bar = row.second;
            CAPTURE(label);
            const auto value = drawn_at(label) - Point<int16_t>(1, 1);
            CHECK(value.x() + static_cast<int>(label.size()) * 6 == bar.r());
            CHECK(std::abs(value.y() + 6 - bar.get_vertical().center()) <= 1);
        }
        const auto name = drawn_at("Badge") - Point<int16_t>(1, 1);
        CHECK(name.x() == layout.name.l());
        CHECK(std::abs(name.y() + 6 - layout.name.get_vertical().center()) <= 1);
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The EXP label names the current channel, counted from 1, after the percentage")
{
    test_support::HudFixture hud;
    // The in-game 800 x 450 view.
    desktop(640, 360);
    CharStats stats = make_stats("Channel");
    stats.set_exp(ExpTable::values[10] / 4);
    UIPlayerStatus status(stats);
    for (const auto& [channel, label] : {std::pair{0, "EXP 25.00%  Ch. 1"}, std::pair{2, "EXP 25.00%  Ch. 3"},
         std::pair{19, "EXP 25.00%  Ch. 20"}, std::pair{255, "EXP 25.00%  Ch. 256"}})
    {
        const int number = channel;
        CAPTURE(number);
        stats.set_channel(static_cast<uint8_t>(channel));
        CHECK(stats.get_channel() == channel);
        redraw(status);
        CHECK(drawn(label));
        CHECK_FALSE(drawn("EXP 25.00%"));
        // The whole label stays in the strip.
        CHECK(UnifiedHudLayout::current().exp_label.contains(drawn_at(label)));
    }
    // A new character starts on the first channel until SET_FIELD says otherwise.
    CHECK(make_stats("Fresh").get_channel() == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The EXP label sits on a black strip that fades out to the right, over the EXP line")
{
    test_support::HudFixture hud;
    // The in-game views: 800 x 450, 800 x 500, 800 x 600, and the 710 x 400 phone.
    for (const auto& size : {std::pair{640, 360}, std::pair{640, 400}, std::pair{640, 480}, std::pair{568, 320}})
    {
        const auto [width, height] = size;
        CAPTURE(size.first);
        desktop(static_cast<int16_t>(width), static_cast<int16_t>(height));
        CharStats stats = make_stats("Strip");
        UIPlayerStatus status(stats);
        redraw(status);
        const auto layout = UnifiedHudLayout::current();
        const auto strip = std::find_if(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
            [&](const auto& draw) { return draw.bounds == layout.exp_label; });
        REQUIRE(strip != test_support::rgba_draws.end());
        // One generated fade texture in black at 55 %, drawn before the label.
        CHECK(strip->id != 0);
        CHECK(same_rgb(strip->color, Color(0x000000FFu)));
        CHECK(std::abs(strip->color.a() - 0.55f) < 0.01f);
        const auto label = drawn_at("EXP 0.00%  Ch. 1");
        CHECK(layout.exp_label.contains(label));
        CHECK(layout.exp_label.b() == layout.exp.t());
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("On the live 844x390 phone the badge touches the screen top and the EXP bar the screen bottom")
{
    test_support::HudFixture hud;
    // iPhone landscape: 47 CSS px side insets and a 21 px home-indicator inset, in the zoomed game view.
    Constants::set_viewport_metrics(844, 390, 1);
    Constants::set_usable_ui(47, 0, 797, 369, true, false);
    REQUIRE(Constants::zoom_game_ui(true));
    CharStats stats = make_stats("Edges");
    stats.set_exp(ExpTable::values[10] / 2);
    UIPlayerStatus status(stats);
    redraw(status);
    const auto layout = UnifiedHudLayout::current();
    const auto screen = Constants::screen_ui();
    CHECK(extent_of(UIStyle::BADGE) == layout.badge);
    CHECK(layout.badge.t() == screen.t());
    // The EXP track spans the whole screen width at its bottom, through the safe insets, 4 px tall.
    CHECK(layout.exp == Rectangle<int16_t>(screen.l(), screen.r(),
        static_cast<int16_t>(screen.b() - Constants::ui_pixels(4)), screen.b()));
    const auto fill = extent_of(UIStyle::EXP);
    CHECK(fill == Rectangle<int16_t>(screen.l(), static_cast<int16_t>(screen.l() + filled(layout.exp, 0.5f)),
        layout.exp.t(), screen.b()));
    // The label starts at the left safe inset, just above the bar.
    CHECK(layout.exp_label.l() == Constants::usable_ui().l());
    CHECK(layout.exp_label.b() == layout.exp.t());
    CHECK(layout.exp_label.contains(drawn_at("EXP 50.00%  Ch. 1")));
    REQUIRE(Constants::zoom_game_ui(false));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}