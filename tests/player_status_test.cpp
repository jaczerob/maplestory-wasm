#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Character/ExpTable.h"
#include "client/Constants.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIPlayerStatus.h"

#include <algorithm>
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
}

TEST_CASE("Player status fills the layout status and EXP rects with readable values")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    CharStats stats = make_stats("Status");
    UIPlayerStatus status(stats);
    const auto layout = UnifiedHudLayout::current();
    CHECK(status.panel_bounds() == layout.status);
    CHECK(status.is_in_range({layout.status.get_horizontal().center(), layout.status.get_vertical().center()}));
    CHECK_FALSE(status.is_in_range({layout.exp.l(), layout.exp.t()}));

    status.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "100 / 100") == 2);
    CHECK(drawn("Lv. 10"));
    CHECK(drawn("Status"));
    CHECK(drawn("0.00%"));

    stats.set_stat(Maplestat::HP, 0);
    stats.set_stat(Maplestat::MP, 0);
    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    status.update();
    test_support::drawn_text.clear();
    status.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "0 / 0") == 2);
    CHECK(drawn("Lv. " + std::to_string(ExpTable::LEVELCAP)));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Long names are shortened to the status rect and the panel follows resizes")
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
    CHECK(static_cast<int>(shortened->size()) * 6 <= UnifiedHudLayout::current().status.width());

    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    status.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(status.panel_bounds() == UnifiedHudLayout::current().status);

    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    status.update();
    CHECK(status.panel_bounds().width() == 0);
    test_support::drawn_text.clear();
    status.draw(1.0f);
    CHECK_FALSE(drawn("Lv. 10"));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

namespace
{
    using Draws = std::vector<test_support::RgbaDraw>;

    Draws draws_of(const Color& color)
    {
        Draws found;
        for (const auto& draw : test_support::rgba_draws)
            if (draw.color.r() == color.r() && draw.color.g() == color.g() && draw.color.b() == color.b())
                found.push_back(draw);
        return found;
    }

    // Fill width of a bar drawn on `track` at `fraction`.
    int16_t fill_width(const test_support::RgbaDraw& track, float fraction)
    {
        return static_cast<int16_t>(std::lround(fraction * (track.bounds.width() - 2 * UIStyle::BORDER)));
    }

    void desktop(int16_t width, int16_t height)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, false, false);
    }

    // Returns the bar tracks in draw order: EXP, HP, MP.
    Draws draw_bars(UIPlayerStatus& status)
    {
        status.update();
        test_support::rgba_draws.clear();
        status.draw(1.0f);
        return draws_of(UIStyle::BAR_TRACK);
    }
}

TEST_CASE("HP, MP and EXP bars fill in proportion to their values")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    CharStats stats = make_stats("Bars");
    stats.set_stat(Maplestat::HP, 50);
    stats.set_stat(Maplestat::MP, 25);
    stats.set_exp(ExpTable::values[10] / 2);
    UIPlayerStatus status(stats);
    const auto tracks = draw_bars(status);
    REQUIRE(tracks.size() == 3);
    const auto hp = draws_of(UIStyle::HP_FILL);
    const auto mp = draws_of(UIStyle::MP_FILL);
    const auto exp = draws_of(UIStyle::EXP_FILL);
    REQUIRE(hp.size() == 1);
    REQUIRE(mp.size() == 1);
    REQUIRE(exp.size() == 1);
    CHECK(hp[0].bounds.width() == fill_width(tracks[1], 0.5f));
    CHECK(mp[0].bounds.width() == fill_width(tracks[2], 0.25f));
    CHECK(exp[0].bounds.width() == fill_width(tracks[0], 0.5f));
    CHECK(drawn("50 / 100"));
    CHECK(drawn("25 / 100"));
    CHECK(drawn("50.00%"));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Bars are empty at zero, full at the maximum, and clamped beyond it")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    CharStats stats = make_stats("Limits");
    UIPlayerStatus status(stats);

    stats.set_stat(Maplestat::HP, 0);
    stats.set_stat(Maplestat::MP, 0);
    auto tracks = draw_bars(status);
    REQUIRE(tracks.size() == 3);
    CHECK(draws_of(UIStyle::HP_FILL).empty());
    CHECK(draws_of(UIStyle::MP_FILL).empty());
    CHECK(draws_of(UIStyle::EXP_FILL).empty());

    stats.set_stat(Maplestat::HP, 100);
    stats.set_stat(Maplestat::MP, 65535);
    tracks = draw_bars(status);
    CHECK(draws_of(UIStyle::HP_FILL)[0].bounds.width() == fill_width(tracks[1], 1.0f));
    CHECK(draws_of(UIStyle::MP_FILL)[0].bounds.width() == fill_width(tracks[2], 1.0f));

    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    tracks = draw_bars(status);
    REQUIRE(tracks.size() == 3);
    CHECK(draws_of(UIStyle::HP_FILL).empty());
    CHECK(draws_of(UIStyle::MP_FILL).empty());

    stats.set_exp(ExpTable::values[10] * 2);
    tracks = draw_bars(status);
    CHECK(draws_of(UIStyle::EXP_FILL)[0].bounds.width() == fill_width(tracks[0], 1.0f));
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    draw_bars(status);
    CHECK(draws_of(UIStyle::EXP_FILL).empty());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The name and level row stays above the bars at 1280x800 and 568x320")
{
    test_support::HudFixture hud;
    CharStats stats = make_stats(std::string(40, 'W'));
    UIPlayerStatus status(stats);
    for (const auto size : {std::pair<int16_t, int16_t>{1280, 800}, {568, 320}})
    {
        desktop(size.first, size.second);
        status.update_screen(size.first, size.second);
        const auto tracks = draw_bars(status);
        REQUIRE(tracks.size() == 3);
        const auto badge = draws_of(UIStyle::ACCENT);
        REQUIRE_FALSE(badge.empty());
        const auto panel = status.panel_bounds();
        CHECK(tracks[1].bounds.t() >= badge[0].bounds.b());
        CHECK(tracks[1].bounds.b() <= tracks[2].bounds.t());
        CHECK(tracks[2].bounds.b() <= panel.b());
        CHECK(tracks[1].bounds.l() >= panel.l());
        CHECK(tracks[1].bounds.r() <= panel.r());
        CHECK(badge[0].bounds.r() <= panel.r());
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("HP and MP bars are tall enough for centered cur / max labels on desktop and touch")
{
    test_support::HudFixture hud;
    CharStats stats = make_stats("Readable");
    stats.set_stat(Maplestat::HP, 75);
    UIPlayerStatus status(stats);
    struct Screen { int16_t width; int16_t height; bool touch; };
    for (const auto screen : {Screen{1280, 800, false}, Screen{1280, 720, false}, Screen{2560, 1440, false},
         Screen{568, 320, true}})
    {
        CAPTURE(screen.width);
        Constants::set_viewport_metrics(screen.width, screen.height, 1);
        Constants::set_usable_ui(0, 0, screen.width, screen.height, screen.touch, false);
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        const auto tracks = draw_bars(status);
        REQUIRE(tracks.size() == 3);
        const auto badge = draws_of(UIStyle::ACCENT);
        REQUIRE(badge.size() == 1);
        const auto panel = status.panel_bounds();

        for (const auto& row : {std::pair{"75 / 100", tracks[1]}, std::pair{"100 / 100", tracks[2]}})
        {
            const std::string label = row.first;
            CAPTURE(label);
            const auto& bar = row.second.bounds;
            CHECK(bar.height() >= 10);
            CHECK(bar.t() > badge[0].bounds.b());
            CHECK(bar.b() <= panel.b());
            const auto found = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), label);
            REQUIRE(found != test_support::drawn_text.end());
            const auto at = test_support::text_positions[found - test_support::drawn_text.begin()];
            // The double's text is 12 px tall with glyphs centered 9 px below the draw point.
            CHECK(at.x() == bar.get_horizontal().center());
            CHECK(std::abs(at.y() + 9 - bar.get_vertical().center()) <= 1);
        }
        CHECK(tracks[1].bounds.b() <= tracks[2].bounds.t());

        // The name sits in the badge's row, above the HP bar.
        const auto name = std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Readable");
        REQUIRE(name != test_support::drawn_text.end());
        const auto name_center = test_support::text_positions[name - test_support::drawn_text.begin()].y() + 9;
        CHECK(name_center >= badge[0].bounds.t());
        CHECK(name_center <= badge[0].bounds.b());
        CHECK(badge[0].bounds.t() >= panel.t());
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("HP and MP labels show on desktop and hide with the panel when the layout has no room")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(1280, 800, 1);
    Constants::set_usable_ui(0, 0, 1280, 800, false, false);
    CharStats stats = make_stats("Thin");
    UIPlayerStatus status(stats);
    status.update();
    status.draw(1.0f);
    CHECK(drawn("100 / 100"));

    // A short status rect (software keyboard open) leaves no room; nothing but EXP draws.
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    status.update();
    test_support::drawn_text.clear();
    status.draw(1.0f);
    CHECK_FALSE(drawn("100 / 100"));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The portrait is framed only when a character look is available")
{
    test_support::HudFixture hud;
    desktop(1280, 720);
    CharStats stats = make_stats("Portrait");
    UIPlayerStatus plain(stats);
    plain.update();
    test_support::rgba_draws.clear();
    plain.draw(1.0f);
    const auto without = test_support::rgba_draws.size();

    // draw_head is a test double that never dereferences the look.
    alignas(CharLook) static const char placeholder[1] = {};
    UIPlayerStatus framed(stats, reinterpret_cast<const CharLook*>(placeholder));
    framed.update();
    test_support::rgba_draws.clear();
    framed.draw(1.0f);
    CHECK(test_support::rgba_draws.size() == without + 2);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
