#include "support/map_fixture.h"
#include "client/IO/Components/MiniMapTerrain.h"
#include <doctest/doctest.h>

TEST_CASE("Simple minimap projects platforms and ropes and excludes terrain outside the canvas")
{
    using namespace jrc;
    test_support::MapFixture map({test_support::foothold(1, -20, 20, 100, 40),
        test_support::foothold(2, 500, 500, 600, 500)}, {test_support::rope(1, 20, 0, 80)});
    const auto segments = minimap_terrain(map.root(), {20, 0}, 2, {50, 50});
    REQUIRE(segments.size() == 2);
    CHECK((segments[0].from == Point<int16_t>{0, 10}));
    CHECK((segments[0].to == Point<int16_t>{49, 20}));
    CHECK_FALSE(segments[0].rope);
    CHECK(segments[1].rope);
    CHECK((segments[1].from == Point<int16_t>{20, 0}));
    CHECK((segments[1].to == Point<int16_t>{20, 40}));
    CHECK(minimap_terrain(map.root(), {}, 0, {50, 50}).empty());
    CHECK(minimap_terrain(map.root(), {}, 2, {}).empty());
    CHECK(minimap_terrain({}, {}, 2, {50, 50}).empty());
}
