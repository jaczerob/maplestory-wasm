#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/Components/TextTooltip.h"
#include "client/IO/Components/MapTooltip.h"
#include "client/IO/Components/SkillTooltip.h"
#include "client/IO/Components/ItemTooltip.h"
#include "client/IO/Components/Tooltip.h"
#include "client/Constants.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}

    Text::Layout GraphicsGL::createlayout(const std::string& text, Text::Font,
        Text::Alignment, int16_t maxwidth, bool)
    {
        const int16_t natural_width = static_cast<int16_t>(text.size() * 6);
        const int16_t width = maxwidth ? std::min(natural_width, maxwidth) : natural_width;
        const int16_t lines = width ? std::max<int16_t>(1, (natural_width + width - 1) / width) : 0;
        return {{}, std::vector<int16_t>(text.size(), 6), width, lines * 14, width, lines * 14};
    }

    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&,
        Text::Font, Text::Color, Text::Background, const Range<int16_t>*) {}
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
}

using namespace jrc;

TEST_CASE("Tooltip placement offsets and flips inside the logical viewport")
{
    Constants::set_viewsize(800, 600);

    const Rectangle<int16_t> bounds(-5, 210, -2, 125);
    CHECK((tooltip_position({100, 100}, bounds) == Point<int16_t>(121, 118)));
    CHECK((tooltip_position({790, 590}, bounds) == Point<int16_t>(564, 449)));
    CHECK((tooltip_position({790, 100}, bounds) == Point<int16_t>(564, 118)));
    CHECK((tooltip_position({100, 590}, bounds) == Point<int16_t>(121, 449)));
}

TEST_CASE("Oversized tooltips retain a reachable top-left edge")
{
    Constants::set_viewsize(320, 200);

    CHECK((tooltip_position({310, 190}, {-5, 500, -2, 240}) == Point<int16_t>(5, 2)));
}

TEST_CASE("Tooltip placement flips at safe insets and the keyboard edge")
{
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(16, 12, 552, 165, true, false);
    const auto viewport = Constants::usable_ui();
    const Rectangle<int16_t> bounds(-5, 210, -2, 125);
    const Point<int16_t> cursor{static_cast<int16_t>(viewport.r() - 4),
        static_cast<int16_t>(viewport.b() - 4)};
    const auto anchor = tooltip_position(cursor, bounds);
    CHECK(viewport.contains(anchor + bounds.getlt()));
    CHECK(viewport.contains(anchor + bounds.getrb()));
    CHECK(anchor.x() < cursor.x());
    CHECK(anchor.y() < cursor.y());

    const Rectangle<int16_t> oversized(-5, 800, -2, 500);
    CHECK(tooltip_position(cursor, oversized) + oversized.getlt() == viewport.getlt());
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Text, map, skill, and item tooltip textures stay in the viewport at every corner")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile items("Item.nx", nl::nx::item);
    Constants::set_viewsize(800, 600);

    TextTooltip text;
    REQUIRE(text.set_text("A long tooltip label that wraps across several lines", 150));
    MapTooltip map;
    map.set_title(Tooltip::WORLDMAP, "A map with a long title", true);
    map.set_desc("A description that wraps over multiple lines.");
    SkillTooltip skill_tooltip;
    skill_tooltip.set_skill(1000, 1, 2, 0);
    ItemTooltip item;
    REQUIRE(item.set_item(2000000));

    const Point<int16_t> corners[] = {{0, 0}, {799, 0}, {0, 599}, {799, 599}};
    const Tooltip* tooltips[] = {&text, &map, &skill_tooltip, &item};
    for (Point<int16_t> corner : corners)
    {
        for (const Tooltip* tooltip : tooltips)
        {
            test_support::draws.clear();
            tooltip->draw(corner);
            REQUIRE(!test_support::draws.empty());
            for (const auto& draw : test_support::draws)
            {
                CHECK(draw.bounds.l() >= 0);
                CHECK(draw.bounds.t() >= 0);
                CHECK(draw.bounds.r() <= Constants::viewwidth());
                CHECK(draw.bounds.b() <= Constants::viewheight());
            }
        }
    }
}
