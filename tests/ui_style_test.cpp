#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/IO/Components/UIStyle.h"

#include <algorithm>
#include <cmath>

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

TEST_CASE("Rounded fills are solid strips plus four cached corners, at any size")
{
    test_support::HudFixture hud;
    const Rectangle<int16_t> card{10, 50, 20, 60};
    UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);
    auto& draws = test_support::rgba_draws;
    REQUIRE(draws.size() == 7);
    // Middle column and side strips are solid fills; the corners are textures of the radius.
    CHECK(draws[0].id == 0);
    CHECK(draws[0].bounds == Rectangle<int16_t>(16, 44, 20, 60));
    CHECK(draws[1].bounds == Rectangle<int16_t>(10, 16, 26, 54));
    CHECK(draws[2].bounds == Rectangle<int16_t>(44, 50, 26, 54));
    CHECK(draws[3].bounds == Rectangle<int16_t>(10, 16, 20, 26));
    CHECK(draws[6].bounds == Rectangle<int16_t>(44, 50, 54, 60));
    for (size_t i = 3; i < 7; ++i)
    {
        CHECK(draws[i].id != 0);
        CHECK(draws[i].width == UIStyle::CARD_RADIUS);
        CHECK(draws[i].color.a() == doctest::Approx(UIStyle::CARD.a()));
    }

    // A larger card reuses the same corner textures.
    const auto corners = draws[3].id;
    draws.clear();
    UIStyle::draw_rounded({0, 900, 0, 700}, UIStyle::CARD_RADIUS, UIStyle::CARD);
    REQUIRE(draws.size() == 7);
    CHECK(draws[3].id == corners);

    // A zero radius is one solid fill; a radius above half the height makes a pill.
    draws.clear();
    UIStyle::draw_rounded({0, 30, 0, 10}, 0, UIStyle::BODY);
    REQUIRE(draws.size() == 1);
    CHECK(draws[0].bounds == Rectangle<int16_t>(0, 30, 0, 10));
    draws.clear();
    // A pill has no side strips: the middle column and four corners of half the height.
    UIStyle::draw_rounded({0, 30, 0, 10}, 99, UIStyle::HP);
    REQUIRE(draws.size() == 5);
    CHECK(draws[0].bounds == Rectangle<int16_t>(5, 25, 0, 10));
    CHECK(draws[1].width == 5);

    draws.clear();
    UIStyle::draw_circle({0, 60, 0, 20}, UIStyle::ORANGE);
    REQUIRE(draws.size() == 1);
    CHECK(draws[0].bounds == Rectangle<int16_t>(20, 40, 0, 20));

    // Empty shapes and invisible colours draw nothing.
    draws.clear();
    UIStyle::draw_rounded({}, 4, UIStyle::HUD_FILL);
    UIStyle::draw_rounded({0, 10, 0, 10}, 4, Color());
    UIStyle::draw_outline({0, 10, 0, 10}, 4, 0, UIStyle::ORANGE);
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.0f, UIStyle::TRACK);
    UIStyle::draw_ring({0, 20, 0, 20}, 0, UIStyle::ORANGE);
    UIStyle::draw_circle({0, 20, 0, 20}, Color());
    CHECK(draws.empty());
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.3f, UIStyle::TRACK);
    UIStyle::draw_cooldown({0, 20, 0, 20}, 0.3001f, UIStyle::TRACK);
    REQUIRE(draws.size() == 2);
    CHECK(draws[0].id == draws[1].id);
}

TEST_CASE("Bars draw a TRACK and a fill covering their fraction, clamped")
{
    test_support::HudFixture hud;
    const Rectangle<int16_t> bar{0, 180, 0, 8};
    const auto fills = [](float fraction) {
        test_support::rgba_draws.clear();
        UIStyle::draw_bar({0, 180, 0, 8}, 3, fraction, UIStyle::HP);
        std::vector<Rectangle<int16_t>> found;
        for (const auto& draw : test_support::rgba_draws)
            if (draw.color.r() == UIStyle::HP.r() && draw.id == 0 && draw.bounds.t() == 0) found.push_back(draw.bounds);
        return found;
    };
    CHECK(fills(0.0f).empty());
    CHECK(fills(-1.0f).empty());
    REQUIRE_FALSE(fills(0.5f).empty());
    CHECK(fills(0.5f).front().r() == 90 - 3);
    CHECK(fills(2.0f).front().r() == bar.r() - 3);
    test_support::rgba_draws.clear();
    UIStyle::draw_bar(bar, 3, 0.5f, UIStyle::HP);
    CHECK(test_support::rgba_draws.front().color.a() == doctest::Approx(UIStyle::TRACK.a()));
}

TEST_CASE("Palette tokens match the spec and shading keeps alpha")
{
    const auto rgb = [](const Color& color) {
        return (static_cast<uint32_t>(std::lround(color.r() * 255)) << 16) |
            (static_cast<uint32_t>(std::lround(color.g() * 255)) << 8) | static_cast<uint32_t>(std::lround(color.b() * 255));
    };
    CHECK(rgb(UIStyle::HEADER) == 0x415066u);
    CHECK(rgb(UIStyle::BODY) == 0xF2F2F2u);
    CHECK(rgb(UIStyle::ORANGE) == 0xEE7546u);
    CHECK(rgb(UIStyle::STEEL) == 0x4C87B0u);
    CHECK(rgb(UIStyle::BADGE_EDGE) == 0xD8B25Au);
    CHECK(UIStyle::HUD_FILL.a() == doctest::Approx(0.72).epsilon(0.01));
    CHECK(UIStyle::HUD_STRONG.a() == doctest::Approx(0.92).epsilon(0.01));
    CHECK(UIStyle::TRACK.a() == doctest::Approx(0.45).epsilon(0.01));
    CHECK(UIStyle::CARD_RADIUS == 6);
    CHECK(UIStyle::SLOT_RADIUS == 4);
    CHECK(UIStyle::KEY_RADIUS == 3);

    const auto lighter = UIStyle::shade(UIStyle::HUD_FILL, 0.06f);
    const auto darker = UIStyle::shade(UIStyle::ORANGE, -0.10f);
    CHECK(lighter.r() > UIStyle::HUD_FILL.r());
    CHECK(lighter.a() == UIStyle::HUD_FILL.a());
    CHECK(darker.r() == doctest::Approx(UIStyle::ORANGE.r() * 0.9f));
    CHECK(UIStyle::shade(UIStyle::ORANGE, 0.0f).r() == UIStyle::ORANGE.r());
    CHECK(UIStyle::shade(UIStyle::ORANGE, 5.0f).r() == doctest::Approx(1.0f));
    CHECK(UIStyle::shade(UIStyle::ORANGE, -5.0f).g() == doctest::Approx(0.0f));
}

TEST_CASE("Fade masks are opaque in the middle and ramp to transparent over each end's share")
{
    const auto alpha = [](const std::vector<uint8_t>& mask, int16_t width, int x, int y) {
        return mask[static_cast<size_t>(y) * width + x];
    };
    const auto both = UIStyle::fade_mask(100, 4, 30, 30);
    REQUIRE(both.size() == 400);
    CHECK(alpha(both, 100, 50, 2) == 255);
    CHECK(alpha(both, 100, 0, 0) < 10);
    CHECK(alpha(both, 100, 99, 3) < 10);
    CHECK(alpha(both, 100, 15, 1) > 100);
    CHECK(alpha(both, 100, 15, 1) < 160);
    // Every row is the same and the ramp only rises toward the middle.
    for (int x = 0; x < 100; ++x) CHECK(alpha(both, 100, x, 0) == alpha(both, 100, x, 3));
    for (int x = 1; x <= 50; ++x) CHECK(alpha(both, 100, x, 0) >= alpha(both, 100, x - 1, 0));

    const auto right = UIStyle::fade_mask(40, 2, 0, 100);
    CHECK(alpha(right, 40, 0, 0) > 245);
    CHECK(alpha(right, 40, 39, 0) < 10);
    for (int x = 1; x < 40; ++x) CHECK(alpha(right, 40, x, 1) < alpha(right, 40, x - 1, 1));

    const auto solid = UIStyle::fade_mask(8, 2, 0, 0);
    CHECK(std::all_of(solid.begin(), solid.end(), [](uint8_t value) { return value == 255; }));
    CHECK(UIStyle::fade_mask(0, 4, 30, 30).empty());
    CHECK(UIStyle::fade_mask(10, 0, 30, 30).empty());
}

TEST_CASE("A fade draws one generated texture over its bounds and nothing when empty or invisible")
{
    test_support::HudFixture hud;
    UIStyle::draw_fade({10, 110, 20, 40}, UIStyle::HUD_FILL, 30, 30);
    REQUIRE(test_support::rgba_draws.size() == 1);
    const auto first = test_support::rgba_draws.front();
    CHECK(first.id != 0);
    CHECK(first.bounds == Rectangle<int16_t>(10, 110, 20, 40));
    CHECK(first.width == 100);
    CHECK(first.height == 20);
    // The same size and fades reuse the cached texture; other fades get their own.
    UIStyle::draw_fade({200, 300, 20, 40}, UIStyle::HUD_FILL, 30, 30);
    UIStyle::draw_fade({10, 110, 20, 40}, UIStyle::HUD_FILL, 0, 100);
    REQUIRE(test_support::rgba_draws.size() == 3);
    CHECK(test_support::rgba_draws[1].id == first.id);
    CHECK(test_support::rgba_draws[2].id != first.id);

    test_support::rgba_draws.clear();
    UIStyle::draw_fade({}, UIStyle::HUD_FILL, 30, 30);
    UIStyle::draw_fade({10, 110, 20, 40}, Color(), 30, 30);
    CHECK(test_support::rgba_draws.empty());
}
