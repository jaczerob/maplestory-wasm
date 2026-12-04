#include "support/assets.h"

#include <doctest/doctest.h>

#include "nlnx/nx.hpp"

// Tests read the loaded parts.
#define private public
#include "client/IO/Components/GuildMark.h"
#undef private
#include "client/Net/Guild.h"

using namespace jrc;

TEST_CASE("Every guild background and mark the emblem editor offers loads in its first and last color")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    for (int32_t background = 1000; background <= 1030; ++background)
        for (const int32_t color : {1, 16})
        {
            CAPTURE(background);
            CAPTURE(color);
            CHECK(GuildMark({background, color, 0, 0}).background.is_valid());
        }
    for (const auto& family : guild::MARK_FAMILIES)
        for (int32_t logo = family.first; logo <= family.last; ++logo)
            for (const int32_t color : {1, 16})
            {
                CAPTURE(logo);
                CAPTURE(color);
                const GuildMark mark({1000, 1, logo, color});
                CHECK(mark.mark.is_valid());
                CHECK_FALSE(mark.empty());
            }
}

TEST_CASE("Backgrounds are 17 px square and marks fit inside them, unknown parts load nothing")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    const GuildMark mark({1001, 2, 3004, 5});
    CHECK(mark.background.get_dimensions() == Point<int16_t>(GuildMark::SIZE, GuildMark::SIZE));
    const auto inner = mark.mark.get_dimensions();
    CHECK(inner.x() > 0);
    CHECK(inner.y() > 0);
    CHECK(inner.x() <= GuildMark::SIZE);
    CHECK(inner.y() <= GuildMark::SIZE);

    const GuildMark unknown({999, 1, 2021, 1});
    CHECK(unknown.empty());
    CHECK(GuildMark({1000, 17, 2000, 17}).empty());
    CHECK(GuildMark(kitty_game_v1_GuildEmblem{}).empty());
}
