#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/IO/Components/UIStyle.h"

#include <algorithm>

using namespace jrc;

namespace
{
    uint8_t at(const std::vector<uint8_t>& mask, int width, int x, int y)
    {
        return mask[static_cast<size_t>(y) * width + x];
    }
}

TEST_CASE("Rounded masks are opaque inside, transparent outside, and anti-aliased on curves")
{
    const auto fill = UIStyle::rounded_mask(40, 20, 8, 0);
    REQUIRE(fill.size() == 40u * 20u);
    CHECK(at(fill, 40, 20, 10) == 255);
    CHECK(at(fill, 40, 0, 10) == 255);
    CHECK(at(fill, 40, 0, 0) == 0);
    CHECK(at(fill, 40, 39, 19) == 0);
    const auto curve = at(fill, 40, 2, 2);
    CHECK(curve > 0);
    CHECK(curve < 255);

    const auto outline = UIStyle::rounded_mask(40, 20, 8, 2);
    CHECK(at(outline, 40, 20, 10) == 0);
    CHECK(at(outline, 40, 20, 0) == 255);
    CHECK(at(outline, 40, 20, 1) == 255);
    CHECK(at(outline, 40, 20, 2) == 0);

    CHECK(UIStyle::rounded_mask(0, 10, 4, 0).empty());
    CHECK(UIStyle::rounded_mask(10, 10, 99, 0)[5 * 10 + 5] == 255);
}

TEST_CASE("Ring and sweep masks cover the expected part of the circle")
{
    const auto disc = UIStyle::ring_mask(20, 20);
    CHECK(at(disc, 20, 10, 10) == 255);
    CHECK(at(disc, 20, 0, 0) == 0);
    const auto ring = UIStyle::ring_mask(20, 2);
    CHECK(at(ring, 20, 10, 10) == 0);
    CHECK(at(ring, 20, 10, 0) > 0);

    const auto none = UIStyle::sweep_mask(20, 0.0f);
    CHECK(std::all_of(none.begin(), none.end(), [](uint8_t alpha) { return alpha == 0; }));
    const auto half = UIStyle::sweep_mask(20, 0.5f);
    CHECK(at(half, 20, 15, 10) == 255);
    CHECK(at(half, 20, 4, 10) == 0);
    const auto quarter = UIStyle::sweep_mask(20, 0.25f);
    CHECK(at(quarter, 20, 14, 5) == 255);
    CHECK(at(quarter, 20, 14, 15) == 0);
    const auto full = UIStyle::sweep_mask(20, 2.0f);
    CHECK(at(full, 20, 4, 10) == 255);
    CHECK(UIStyle::sweep_mask(20, -1.0f) == none);
}

TEST_CASE("Style draws reuse cached textures per size and skip empty shapes")
{
    test_support::HudFixture hud;
    const Rectangle<int16_t> cell{10, 50, 20, 60};
    UIStyle::draw_panel(cell, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
    UIStyle::draw_panel({100, 140, 20, 60}, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
    REQUIRE(test_support::rgba_draws.size() == 4);
    CHECK(test_support::rgba_draws[0].id == test_support::rgba_draws[2].id);
    CHECK(test_support::rgba_draws[1].id == test_support::rgba_draws[3].id);
    CHECK(test_support::rgba_draws[0].id != test_support::rgba_draws[1].id);
    CHECK(test_support::rgba_draws[0].bounds == cell);
    CHECK(test_support::rgba_draws[0].width == 40);
    CHECK(test_support::rgba_draws[0].color.a() == doctest::Approx(UIStyle::CELL.a()));
    CHECK(test_support::rgba_draws[1].color.r() == doctest::Approx(UIStyle::PANEL_BORDER.r()));

    test_support::rgba_draws.clear();
    UIStyle::draw_panel({10, 60, 20, 60}, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
    REQUIRE(test_support::rgba_draws.size() == 2);
    CHECK(test_support::rgba_draws[0].width == 50);

    test_support::rgba_draws.clear();
    UIStyle::draw_circle({0, 60, 0, 20}, UIStyle::ACCENT);
    REQUIRE(test_support::rgba_draws.size() == 1);
    CHECK(test_support::rgba_draws[0].bounds == Rectangle<int16_t>(20, 40, 0, 20));

    test_support::rgba_draws.clear();
    UIStyle::draw_panel({}, 4, UIStyle::PANEL, UIStyle::PANEL_BORDER);
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.0f, UIStyle::COOLDOWN);
    UIStyle::draw_ring({0, 20, 0, 20}, 0, UIStyle::ACCENT);
    UIStyle::draw_circle({0, 20, 0, 20}, Color());
    CHECK(test_support::rgba_draws.empty());
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.3f, UIStyle::COOLDOWN);
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.3001f, UIStyle::COOLDOWN);
    REQUIRE(test_support::rgba_draws.size() == 2);
    CHECK(test_support::rgba_draws[0].id == test_support::rgba_draws[1].id);
}
