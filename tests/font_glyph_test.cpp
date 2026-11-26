#include "client/Graphics/FontGlyph.h"
#include "client/IO/Components/TextFit.h"
#include "client/IO/Keyboard.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

TEST_CASE("FreeType glyph records keep logical metrics and padded raster coverage")
{
    FT_Library library = nullptr;
    REQUIRE(FT_Init_FreeType(&library) == 0);
    FT_Face face = nullptr;
    REQUIRE(FT_New_Face(library, TEST_FONT_PATH, 0, &face) == 0);

    auto raster = jrc::FontGlyph::load(face, 0, 11, 4);
    auto logical = jrc::FontGlyph::load(face, 0, 11, 1);
    REQUIRE(raster.has_value());
    REQUIRE(logical.has_value());
    CHECK(raster->line_height == logical->line_height);

    bool has_coverage = false;
    bool has_fractional_bound = false;
    bool padding_is_zero = true;
    for (size_t i = 0; i < raster->glyphs.size(); ++i)
    {
        const auto& glyph = raster->glyphs[i];
        const auto& base = logical->glyphs[i];
        CHECK(glyph.advance_x == base.advance_x);
        CHECK(glyph.advance_y == base.advance_y);
        has_fractional_bound |= glyph.width % 4 != 0 || glyph.height % 4 != 0 ||
            std::fmod(glyph.left, 1.0f) != 0.0f || std::fmod(glyph.top, 1.0f) != 0.0f;
        has_coverage |= std::any_of(glyph.coverage.begin(), glyph.coverage.end(),
            [](uint8_t value) { return value != 0; });
        for (int x = 0; x < glyph.padded_width; ++x)
        {
            padding_is_zero &= glyph.coverage[static_cast<size_t>(x)] == 0;
            padding_is_zero &= glyph.coverage[static_cast<size_t>(glyph.padded_height - 1) * glyph.padded_width + x] == 0;
        }
        for (int y = 0; y < glyph.padded_height; ++y)
        {
            padding_is_zero &= glyph.coverage[static_cast<size_t>(y) * glyph.padded_width] == 0;
            padding_is_zero &= glyph.coverage[static_cast<size_t>(y) * glyph.padded_width + glyph.padded_width - 1] == 0;
        }
    }

    const auto& space = raster->glyphs[' ' - 32];
    CHECK(space.advance_x > 0);
    CHECK(space.width == 0);
    CHECK(space.height == 0);
    CHECK(space.coverage.size() == 4);
    CHECK(std::all_of(space.coverage.begin(), space.coverage.end(), [](uint8_t value) { return value == 0; }));
    CHECK(has_coverage);
    CHECK(has_fractional_bound);
    CHECK(padding_is_zero);

    CHECK_FALSE(jrc::FontGlyph::load(nullptr, 0, 11).has_value());
    CHECK_FALSE(jrc::FontGlyph::load(face, 0, 0).has_value());
    CHECK_FALSE(jrc::FontGlyph::load(face, 0, std::numeric_limits<FT_UInt>::max()).has_value());

    FT_Done_Face(face);
    FT_Done_FreeType(library);
}

TEST_CASE("Arial 11 quickslot key labels fit one 30 pixel line")
{
    FT_Library library = nullptr;
    REQUIRE(FT_Init_FreeType(&library) == 0);
    FT_Face face = nullptr;
    REQUIRE(FT_New_Face(library, TEST_FONT_PATH, 0, &face) == 0);
    const auto font = jrc::FontGlyph::load(face, 0, 11, 1);
    REQUIRE(font.has_value());

    for (int key = 1; key < 256; ++key)
    {
        if (!jrc::Keyboard::is_bindable_key(static_cast<uint8_t>(key))) continue;
        const std::string name = jrc::Keyboard::display_name(static_cast<uint8_t>(key));
        REQUIRE_FALSE(name.empty());
        int width = 0;
        for (unsigned char ch : name)
        {
            REQUIRE(ch >= 32);
            REQUIRE(ch < 128);
            width += font->glyphs[ch - 32].advance_x;
        }
        CHECK(width <= 30);
    }

    FT_Done_Face(face);
    FT_Done_FreeType(library);
}

TEST_CASE("Every client font centres its real glyph box in odd and even rects")
{
    FT_Library library = nullptr;
    REQUIRE(FT_Init_FreeType(&library) == 0);
    struct Spec { const char* path; FT_UInt size; };
    // A11L, A11M, A11B, A12M, A12B, A13M, A13B, A18M as GraphicsGL::init loads them.
    const Spec specs[] = {{TEST_FONT_PATH, 11}, {TEST_FONT_PATH, 11}, {TEST_BOLD_FONT_PATH, 11},
        {TEST_FONT_PATH, 12}, {TEST_BOLD_FONT_PATH, 12}, {TEST_FONT_PATH, 13}, {TEST_BOLD_FONT_PATH, 13},
        {TEST_FONT_PATH, 18}};
    for (const auto& spec : specs)
    {
        CAPTURE(spec.path);
        CAPTURE(spec.size);
        FT_Face face = nullptr;
        REQUIRE(FT_New_Face(library, spec.path, 0, &face) == 0);
        const auto font = jrc::FontGlyph::load(face, 0, spec.size);
        REQUIRE(font.has_value());
        const jrc::Text::Metrics metrics{static_cast<int16_t>(font->ascent), static_cast<int16_t>(font->descent),
            jrc::FontGlyph::linespace(font->line_height)};
        CHECK(metrics.ascent > 0);
        CHECK(metrics.descent > 0);
        CHECK(metrics.ascent + metrics.descent <= static_cast<int>(spec.size) + 3);
        CHECK(metrics.baseline > metrics.ascent);

        // Ink of letters with caps, ascenders, and descenders, relative to the baseline.
        double ink_top = 0, ink_bottom = 0;
        for (const char letter : std::string("HMbdgjpqy0189"))
        {
            const auto& glyph = font->glyphs[letter - 32];
            ink_top = std::min<double>(ink_top, -glyph.top);
            ink_bottom = std::max<double>(ink_bottom, -glyph.top + glyph.height / jrc::TextDensity::RASTER_SCALE);
        }
        CHECK(ink_top >= -metrics.ascent - 0.5);
        CHECK(ink_bottom <= metrics.descent + 0.5);

        const int box = metrics.ascent + metrics.descent;
        for (int16_t height = static_cast<int16_t>(box - 4); height <= 64; ++height)
        {
            CAPTURE(height);
            const int16_t top = 100;
            const int baseline = jrc::centred_top(metrics, top, height) + metrics.baseline;
            const int above = baseline - metrics.ascent - top, below = top + height - baseline - metrics.descent;
            CHECK(below - above >= 0);
            CHECK(below - above <= 1);
            // The visible ink sits near the rect's middle: within a sixth of the font size.
            const double ink_middle = baseline + (ink_top + ink_bottom) / 2;
            CHECK(std::abs(ink_middle - (top + height / 2.0)) <= spec.size / 6.0 + 0.5);
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
}
