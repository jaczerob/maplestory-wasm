#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/IO/Components/UIIcons.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <set>

using namespace jrc;
using UIIcons::Glyph;

namespace
{
    constexpr int GLYPH_COUNT = static_cast<int>(Glyph::COUNT);

    Glyph glyph_at(int index) { return static_cast<Glyph>(index); }

    // Covered share of the square, 0..1.
    double coverage(const std::vector<uint8_t>& mask)
    {
        return std::accumulate(mask.begin(), mask.end(), 0.0) / 255.0 / std::max<size_t>(mask.size(), 1);
    }

    bool same_color(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b() && a.a() == b.a();
    }

    size_t draws_in(const Color& color)
    {
        return std::count_if(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
            [&](const auto& draw) { return same_color(draw.color, color); });
    }

    // Writes every glyph at 24, 48, and 96 px over the panel navy as a PPM contact sheet.
    void write_contact_sheet(const std::string& path)
    {
        constexpr int sizes[] = {24, 48, 96};
        constexpr int cell = 104, columns = 8;
        const int rows = (GLYPH_COUNT + columns - 1) / columns * 3;
        const int width = columns * cell, height = rows * cell;
        std::vector<uint8_t> image(static_cast<size_t>(width) * height * 3);
        for (size_t i = 0; i < image.size(); i += 3)
        {
            image[i] = UIStyle::PANEL.r() * 255;
            image[i + 1] = UIStyle::PANEL.g() * 255;
            image[i + 2] = UIStyle::PANEL.b() * 255;
        }
        const float tint[] = {UIStyle::GLYPH.r(), UIStyle::GLYPH.g(), UIStyle::GLYPH.b()};
        for (int index = 0; index < GLYPH_COUNT; ++index)
            for (int band = 0; band < 3; ++band)
            {
                const int size = sizes[band];
                const auto rgba = UIIcons::glyph_rgba(glyph_at(index), static_cast<int16_t>(size));
                const int left = index % columns * cell + (cell - size) / 2;
                const int top = (index / columns * 3 + band) * cell + (cell - size) / 2;
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x)
                    {
                        const uint8_t* source = &rgba[(static_cast<size_t>(y) * size + x) * 4];
                        uint8_t* target = &image[(static_cast<size_t>(top + y) * width + left + x) * 3];
                        const float alpha = source[3] / 255.0f;
                        for (int c = 0; c < 3; ++c)
                            target[c] = static_cast<uint8_t>(source[c] * tint[c] * alpha + target[c] * (1 - alpha));
                    }
            }
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        std::ofstream out(path, std::ios::binary);
        out << "P6\n" << width << ' ' << height << "\n255\n";
        out.write(reinterpret_cast<const char*>(image.data()), static_cast<std::streamsize>(image.size()));
    }
}

TEST_CASE("Every glyph covers part of its square at several sizes and nothing at size zero")
{
    for (int index = 0; index < GLYPH_COUNT; ++index)
    {
        CAPTURE(index);
        for (const int16_t size : {12, 24, 48, 96})
        {
            CAPTURE(size);
            const auto mask = UIIcons::glyph_mask(glyph_at(index), size);
            REQUIRE(mask.size() == static_cast<size_t>(size) * size);
            const double covered = coverage(mask);
            CHECK(covered > 0.04);
            CHECK(covered < 0.75);
            // The corners stay clear so the glyph never touches the circle's rim.
            CHECK(mask.front() == 0);
            CHECK(mask.back() == 0);
        }
        const auto large = UIIcons::glyph_mask(glyph_at(index), 48);
        CHECK(std::any_of(large.begin(), large.end(), [](uint8_t alpha) { return alpha > 0 && alpha < 255; }));
        CHECK(std::count(large.begin(), large.end(), uint8_t{255}) > 0);
        CHECK(UIIcons::glyph_mask(glyph_at(index), 0).empty());
        CHECK(UIIcons::glyph_mask(glyph_at(index), -4).empty());
        CHECK(UIIcons::glyph_rgba(glyph_at(index), 0).empty());
    }
    CHECK(coverage(UIIcons::glyph_mask(Glyph::COUNT, 24)) == 0.0);
}

TEST_CASE("Glyphs are distinct and the chevrons mirror each other")
{
    std::set<std::vector<uint8_t>> masks;
    for (int index = 0; index < GLYPH_COUNT; ++index)
        masks.insert(UIIcons::glyph_mask(glyph_at(index), 32));
    CHECK(masks.size() == static_cast<size_t>(GLYPH_COUNT));

    const auto left = UIIcons::glyph_mask(Glyph::CHEVRON_LEFT, 32);
    const auto right = UIIcons::glyph_mask(Glyph::CHEVRON_RIGHT, 32);
    int mismatched = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
            mismatched += std::abs(left[y * 32 + x] - right[y * 32 + 31 - x]) > 64;
    CHECK(mismatched < 8);
    // Left points left: more ink in the left half's middle row than the right chevron has there.
    CHECK(left[16 * 32 + 11] > right[16 * 32 + 11]);
}

TEST_CASE("Glyph pixels are white over a darker offset shadow")
{
    const int16_t size = 48;
    const auto mask = UIIcons::glyph_mask(Glyph::MENU, size);
    const auto rgba = UIIcons::glyph_rgba(Glyph::MENU, size);
    REQUIRE(rgba.size() == mask.size() * 4);
    size_t white = 0, shadow = 0;
    for (size_t i = 0; i < mask.size(); ++i)
    {
        const uint8_t* pixel = &rgba[i * 4];
        if (mask[i] == 255)
        {
            CHECK(pixel[0] == 255);
            CHECK(pixel[3] == 255);
            ++white;
        }
        else if (mask[i] == 0 && pixel[3] > 0)
        {
            CHECK(pixel[0] < 64);
            CHECK(pixel[3] < 255);
            ++shadow;
        }
        else if (mask[i] == 0)
            CHECK(pixel[3] == 0);
    }
    CHECK(white > 0);
    CHECK(shadow > 0);
}

TEST_CASE("Glyph bounds are a centered square of the shorter side")
{
    CHECK(UIIcons::glyph_bounds({0, 100, 0, 100}) == Rectangle<int16_t>(20, 80, 20, 80));
    CHECK(UIIcons::glyph_bounds({10, 110, 0, 50}) == Rectangle<int16_t>(45, 75, 10, 40));
    const auto none = UIIcons::glyph_bounds({5, 5, 5, 5});
    CHECK(none.width() == 0);
    CHECK(none.height() == 0);
}

TEST_CASE("Glyph textures are generated once per glyph and size, then reused")
{
    test_support::HudFixture hud;
    UIIcons::draw_glyph(Glyph::SWORD, {0, 50, 0, 50});
    UIIcons::draw_glyph(Glyph::SWORD, {200, 250, 100, 150});
    UIIcons::draw_glyph(Glyph::SWORD, {0, 80, 0, 80});
    UIIcons::draw_glyph(Glyph::JUMP, {0, 50, 0, 50});
    REQUIRE(test_support::rgba_draws.size() == 4);
    const auto& draws = test_support::rgba_draws;
    CHECK(draws[0].id == draws[1].id);
    CHECK(draws[0].id != draws[2].id);
    CHECK(draws[0].id != draws[3].id);
    CHECK(draws[0].bounds == UIIcons::glyph_bounds({0, 50, 0, 50}));
    CHECK(draws[0].width == 30);
    CHECK(same_color(draws[0].color, UIStyle::GLYPH));
    CHECK(test_support::drew_glyph(Glyph::SWORD, {200, 250, 100, 150}));
    CHECK_FALSE(test_support::drew_glyph(Glyph::JUMP, {200, 250, 100, 150}));
    CHECK_FALSE(test_support::drew_glyph(Glyph::SWORD, {300, 350, 100, 150}));

    // Generated textures come from the cache: make runs once per key and size.
    int made = 0;
    const auto make = [&made]() { ++made; return std::vector<uint8_t>(10 * 10 * 4, 255); };
    UIStyle::draw_generated(9001, {0, 10, 0, 10}, UIStyle::TEXT, make);
    UIStyle::draw_generated(9001, {40, 50, 0, 10}, UIStyle::TEXT, make);
    CHECK(made == 1);
    UIStyle::draw_generated(9001, {0, 12, 0, 10}, UIStyle::TEXT, make);
    CHECK(made == 2);

    test_support::rgba_draws.clear();
    UIIcons::draw_glyph(Glyph::SWORD, {});
    UIIcons::draw_glyph(Glyph::SWORD, {0, 1, 0, 1});
    UIIcons::draw_glyph(Glyph::SWORD, {0, 50, 0, 50}, Color());
    UIStyle::draw_generated(9002, {}, UIStyle::TEXT, make);
    CHECK(test_support::rgba_draws.empty());
    CHECK(made == 2);
}

TEST_CASE("Glyph buttons draw their circle, state colors, and glyph only while placed")
{
    test_support::HudFixture hud;
    GlyphButton button(Glyph::OPTIONS);
    CHECK_FALSE(button.is_active());
    button.draw({});
    CHECK(test_support::rgba_draws.empty());

    const Rectangle<int16_t> area{10, 54, 20, 64};
    button.place(area);
    CHECK(button.is_active());
    CHECK(button.bounds({5, 5}) == Rectangle<int16_t>(15, 59, 25, 69));
    button.draw({});
    CHECK(draws_in(UIStyle::PANEL) == 1);
    CHECK(draws_in(UIStyle::PANEL_BORDER) == 1);
    CHECK(test_support::drew_glyph(Glyph::OPTIONS, area));
    CHECK_FALSE(test_support::drew_glyph(Glyph::QUIT, area));

    for (const auto& [state, fill] : {std::pair{Button::MOUSEOVER, UIStyle::BUTTON_HOVER},
         std::pair{Button::PRESSED, UIStyle::BUTTON_PRESSED}})
    {
        test_support::rgba_draws.clear();
        button.set_state(state);
        button.draw({});
        CHECK(draws_in(fill) == 1);
        CHECK(draws_in(UIStyle::ACCENT) == 1);
        CHECK(draws_in(UIStyle::PANEL_BORDER) == 0);
    }

    button.place({});
    CHECK_FALSE(button.is_active());
    test_support::rgba_draws.clear();
    button.draw({});
    CHECK(test_support::rgba_draws.empty());
}

TEST_CASE("Glyph contact sheet is written for visual review")
{
    const std::string path = "artifacts/glyphs.ppm";
    write_contact_sheet(path);
    CHECK(std::filesystem::file_size(path) > 1000);
}
