#include "client/Graphics/FontGlyph.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/TextLayout.h"
#include "client/IO/Components/TextFit.h"
#include "client/IO/Keyboard.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <string>
#include <vector>

namespace jrc
{
    // Text.cpp's draw path is unused here; layouts come from TextLayout directly.
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
}

namespace
{
    struct FontSpec { const char* path; FT_UInt size; };
    // A11L, A11M, A11B, A12M, A12B, A13M, A13B, A18M as GraphicsGL::init loads them.
    const FontSpec CLIENT_FONTS[] = {{TEST_FONT_PATH, 11}, {TEST_FONT_PATH, 11}, {TEST_BOLD_FONT_PATH, 11},
        {TEST_FONT_PATH, 12}, {TEST_BOLD_FONT_PATH, 12}, {TEST_FONT_PATH, 13}, {TEST_BOLD_FONT_PATH, 13},
        {TEST_FONT_PATH, 18}};

    jrc::TextLayout::Advances uniform(float advance)
    {
        jrc::TextLayout::Advances advances{};
        advances.fill(advance);
        return advances;
    }

    std::vector<std::string> lines_of(const std::string& text, const jrc::Text::Layout& layout)
    {
        std::vector<std::string> lines;
        for (const auto& line : layout)
        {
            std::string words;
            for (const auto& word : line.words)
                words += text.substr(word.first, word.last - word.first);
            lines.push_back(words);
        }
        return lines;
    }
}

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
    bool has_fractional_advance = false;
    bool padding_is_zero = true;
    for (size_t i = 0; i < raster->glyphs.size(); ++i)
    {
        const auto& glyph = raster->glyphs[i];
        const auto& base = logical->glyphs[i];
        // Advances come from the raster, so they keep a fraction of a logical pixel.
        CHECK(std::abs(glyph.advance_x - base.advance_x) <= 1.0f);
        has_fractional_advance |= std::fmod(glyph.advance_x, 1.0f) != 0.0f;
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
    CHECK(has_fractional_advance);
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
        float width = 0;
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
    for (const auto& spec : CLIENT_FONTS)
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

TEST_CASE("Every client font fits the 8192 atlas at the raster scale and leaves room for bitmaps")
{
    FT_Library library = nullptr;
    REQUIRE(FT_Init_FreeType(&library) == 0);
    jrc::FontGlyph::AtlasRows rows;
    for (const auto& spec : CLIENT_FONTS)
    {
        CAPTURE(spec.size);
        FT_Face face = nullptr;
        REQUIRE(FT_New_Face(library, spec.path, 0, &face) == 0);
        const auto font = jrc::FontGlyph::load(face, 0, spec.size);
        REQUIRE(font.has_value());
        const int width = std::accumulate(font->glyphs.begin(), font->glyphs.end(), 0,
            [](int sum, const auto& glyph) { return sum + glyph.padded_width; });
        const auto corner = rows.place(width, font->raster_height + 2, 8192, 8192);
        REQUIRE(corner.has_value());
        CHECK(corner->first + width <= 8192);
        FT_Done_Face(face);
    }
    MESSAGE("font rows end at y = " << rows.bottom());
    CHECK(rows.bottom() <= 8192 / 4);
    FT_Done_FreeType(library);
}

TEST_CASE("Atlas rows wrap full rows and reject strips that do not fit")
{
    jrc::FontGlyph::AtlasRows rows;
    CHECK(rows.place(60, 10, 100, 40) == std::pair{0, 1});
    CHECK(rows.place(40, 12, 100, 40) == std::pair{60, 1});
    // A full row wraps below the tallest strip in it.
    CHECK(rows.place(1, 5, 100, 40) == std::pair{0, 13});
    CHECK(rows.bottom() == 18);
    // Too wide, too tall, or past the bottom: rejected, and the rows stay as they were.
    CHECK_FALSE(rows.place(101, 1, 100, 40).has_value());
    CHECK_FALSE(rows.place(1, 41, 100, 40).has_value());
    CHECK_FALSE(rows.place(100, 30, 100, 40).has_value());
    CHECK(rows.bottom() == 18);
    CHECK(rows.place(99, 22, 100, 40) == std::pair{1, 13});
    CHECK(rows.bottom() == 35);
}

TEST_CASE("A layout's width and caret positions round the sum of fractional advances")
{
    FT_Library library = nullptr;
    REQUIRE(FT_Init_FreeType(&library) == 0);
    for (const auto& spec : CLIENT_FONTS)
    {
        CAPTURE(spec.size);
        FT_Face face = nullptr;
        REQUIRE(FT_New_Face(library, spec.path, 0, &face) == 0);
        const auto font = jrc::FontGlyph::load(face, 0, spec.size);
        REQUIRE(font.has_value());
        jrc::TextLayout::Advances advances{};
        for (size_t i = 0; i < font->glyphs.size(); ++i)
            advances[i + 32] = font->glyphs[i].advance_x;

        for (const std::string text : {"Henesys Hunting Ground I", "illicit lilies", "WWW MMM", "Lv. 34 | 1,204"})
        {
            CAPTURE(text);
            const auto layout = jrc::TextLayout::build(text, advances, 15, jrc::Text::LEFT, 0, false);
            float pen = 0;
            for (size_t i = 0; i < text.size(); ++i)
            {
                CHECK(layout.exact_advance(i) == doctest::Approx(pen));
                CHECK(layout.advance(i) == std::lround(pen));
                pen += jrc::TextLayout::advance(advances, static_cast<unsigned char>(text[i]));
            }
            CHECK(layout.width() == std::lround(pen));
            CHECK(layout.get_endoffset().x() == std::lround(pen));

            const auto centred = jrc::TextLayout::build(text, advances, 15, jrc::Text::CENTER, 0, false);
            CHECK(centred.begin()->position.x() == -(layout.width() / 2));
            const auto right = jrc::TextLayout::build(text, advances, 15, jrc::Text::RIGHT, 0, false);
            CHECK(right.begin()->position.x() == -layout.width());
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);

    CHECK(jrc::TextLayout::build("", uniform(2.5f), 15, jrc::Text::LEFT, 0, false).width() == 0);
    // Characters outside ASCII use the '?' advance.
    auto advances = uniform(0);
    advances['?'] = 3.25f;
    CHECK(jrc::TextLayout::build("\xC3\xA9", advances, 15, jrc::Text::LEFT, 0, false).width() == 7);
}

TEST_CASE("Wrapping with fractional advances breaks where the whole-pixel layout did")
{
    const std::string text = "aaa bbb ccc";
    // Whole advances reproduce the old integer layout exactly.
    const auto whole = jrc::TextLayout::build(text, uniform(10), 15, jrc::Text::LEFT, 75, false);
    CHECK(lines_of(text, whole) == std::vector<std::string>{"aaa bbb", " ccc"});
    CHECK(whole.width() == 70);
    CHECK(whole.height() == 30);
    // The leading space of a wrapped line takes no width.
    CHECK(whole.advance(8) == 0);
    CHECK(whole.get_endoffset().x() == 30);

    // Boundary: a line exactly maxwidth wide fits; a fraction more wraps.
    CHECK(jrc::TextLayout::build("aaaa", uniform(2.5f), 15, jrc::Text::LEFT, 10, false).height() == 15);
    const auto split = jrc::TextLayout::build("aaaa", uniform(2.6f), 15, jrc::Text::LEFT, 10, false);
    CHECK(lines_of("aaaa", split) == std::vector<std::string>{"aaa", "a"});
    CHECK(split.width() == 8);

    // Maple formatting codes and newlines break lines without taking width.
    const auto codes = jrc::TextLayout::build("#bblue#k\\nnext", uniform(4.5f), 15, jrc::Text::LEFT, 0, true);
    CHECK(codes.height() == 30);
    CHECK(codes.width() == 18);
    const std::string plain = "one\ntwo three";
    CHECK(lines_of(plain, jrc::TextLayout::build(plain, uniform(3.5f), 15, jrc::Text::LEFT, 30, false)) ==
        std::vector<std::string>{"one", "two", " three"});
}
