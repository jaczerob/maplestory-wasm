#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/IO/Components/TextFit.h"

#include <cstdlib>
#include <string>
#include <vector>

using namespace jrc;

namespace
{
    // Space above and below the glyph box of font drawn at centred_top in [top, top + height).
    std::pair<int, int> margins(const Text::Metrics& font, int16_t top, int16_t height)
    {
        const int baseline = centred_top(font, top, height) + font.baseline;
        return {baseline - font.ascent - top, top + height - (baseline + font.descent)};
    }
}

TEST_CASE("centred_top balances the glyph box for odd and even heights and every font shape")
{
    // Ascent, descent, and first baseline of the client's fonts (11 to 18 px, regular and bold) and extremes.
    const std::vector<Text::Metrics> fonts{{10, 3, 15}, {11, 3, 17}, {12, 3, 18}, {17, 4, 25}, {1, 0, 2}, {30, 9, 40}};
    for (const auto& font : fonts)
        for (int16_t height = 0; height <= 72; ++height)
            for (const int16_t top : {int16_t(-20), int16_t(0), int16_t(7), int16_t(301)})
            {
                CAPTURE(font.ascent);
                CAPTURE(height);
                CAPTURE(top);
                const auto [above, below] = margins(font, top, height);
                // Odd spare space puts the extra pixel below; a box taller than the rect overflows evenly.
                CHECK(below - above >= 0);
                CHECK(below - above <= 1);
                CHECK(above + below == height - font.ascent - font.descent);
            }
}

TEST_CASE("text_position aligns the glyph box left, centre, or right whatever the text's own alignment")
{
    test_support::HudFixture hud;
    const Rectangle<int16_t> rect(100, 300, 40, 84);
    for (const auto own : {Text::LEFT, Text::CENTER, Text::RIGHT})
    {
        CAPTURE(own);
        // The double is 6 px per character: "Label" is 30 wide; its draw x is its alignment anchor.
        const Text label(Text::A12B, own, Text::WHITE, "Label");
        const int anchor = own == Text::LEFT ? 0 : own == Text::CENTER ? 15 : 30;
        CHECK(text_position(label, rect, Text::LEFT).x() == 100 + anchor);
        CHECK(text_position(label, rect, Text::CENTER).x() == 185 + anchor);
        CHECK(text_position(label, rect, Text::RIGHT).x() == 270 + anchor);
        // The double's 12 px glyph box starts at the draw y: centred in 44 px.
        CHECK(text_position(label, rect, Text::CENTER).y() == 56);
    }

    // Text wider than the rect overflows symmetrically when centred and from the edge otherwise.
    const Text wide(Text::A12B, Text::LEFT, Text::WHITE, std::string(50, 'W'));
    CHECK(text_position(wide, rect, Text::CENTER).x() == 100 - 50);
    CHECK(text_position(wide, rect, Text::RIGHT).x() == 0);
    // An empty rect still yields a finite position at its origin.
    CHECK(text_position(wide, {}, Text::LEFT) == Point<int16_t>(0, -6));
}

TEST_CASE("draw_text_in draws once at text_position, and twice with a 1 px shadow for HUD text")
{
    test_support::HudFixture hud;
    const Rectangle<int16_t> rect(0, 60, 0, 28);
    const Text label(Text::A11B, Text::LEFT, Text::WHITE, "42");
    draw_text_in(label, rect, Text::RIGHT);
    REQUIRE(test_support::text_positions.size() == 1);
    CHECK(test_support::text_positions[0] == text_position(label, rect, Text::RIGHT));

    test_support::HudFixture::reset();
    draw_text_in(label, rect, Text::CENTER, Color::WHITE, true);
    REQUIRE(test_support::text_positions.size() == 2);
    const auto at = text_position(label, rect, Text::CENTER);
    CHECK(test_support::text_positions[0] == at + Point<int16_t>(1, 1));
    CHECK(test_support::text_positions[1] == at);
    CHECK((test_support::drawn_text == std::vector<std::string>{"42", "42"}));
}

TEST_CASE("fit_text shortens with an ellipsis, keeps fitting text, and clears what cannot fit")
{
    test_support::HudFixture hud;
    Text label(Text::A12M, Text::LEFT, Text::WHITE, "Henesys Hunting Ground");
    fit_text(label, 60);
    CHECK(label.get_text() == "Henesys...");
    CHECK(label.width() <= 60);
    Text fits(Text::A12M, Text::LEFT, Text::WHITE, "Lith");
    fit_text(fits, 24);
    CHECK(fits.get_text() == "Lith");
    fit_text(fits, 5);
    CHECK(fits.get_text().empty());
}
