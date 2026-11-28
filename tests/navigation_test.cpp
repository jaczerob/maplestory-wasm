#include "support/map_fixture.h"
#include "client/Gameplay/Physics/Navigation.h"

#include <doctest/doctest.h>

#include <tuple>

using namespace jrc;
using namespace test_support;

namespace
{
    struct World
    {
        MapFixture fixture;
        Physics physics;
        MapInfo map;
        Navigation navigation;

        World(std::vector<MapNode> floors, std::vector<MapNode> ropes = {})
            : fixture(std::move(floors), std::move(ropes)), physics(fixture.root()["foothold"]),
              map(fixture.root(), physics.get_fht().get_walls(), physics.get_fht().get_borders())
        {
            navigation.reset(physics, map, 0.16f, 4.5f);
        }
    };

    bool uses(const std::vector<Navigation::Step>& path, Navigation::Action action)
    {
        return std::any_of(path.begin(), path.end(), [&](const auto& step) { return step.action == action; });
    }
}

TEST_CASE("Walking off a ledge onto a wall falls instead of standing on the wall")
{
    // Floor 1 drops by wall 2 to floor 3 on the right; floor 4 drops by wall 5 to floor 6 on the left.
    World world({foothold(1, 0, 200, 150, 200, 0, 2), foothold(2, 150, 200, 150, 300, 1, 3),
        foothold(3, 150, 300, 400, 300, 2, 0), foothold(4, 600, 200, 750, 200, 5, 0),
        foothold(5, 600, 300, 600, 200, 6, 4), foothold(6, 450, 300, 600, 300, 0, 5)});
    const auto& tree = world.physics.get_fht();
    const auto step = [&](uint16_t fhid, double x) {
        PhysicsObject body;
        body.fhid = fhid;
        body.onground = true;
        body.set_x(x);
        body.set_y(200);
        tree.update_fh(body);
        return body;
    };

    for (const auto& [from, x, below] : {std::tuple{1, 151.0, 3}, std::tuple{4, 598.5, 6}})
    {
        CAPTURE(from);
        const auto body = step(static_cast<uint16_t>(from), x);
        CHECK(body.fhid == below);
        CHECK_FALSE(tree.get_fh(body.fhid).is_wall());
        CHECK_FALSE(body.onground);
    }

    // Floor-to-floor and within-floor steps stay grounded.
    World flat({foothold(1, 0, 200, 150, 200, 0, 2), foothold(2, 150, 200, 300, 200, 1, 0)});
    PhysicsObject body;
    body.fhid = 1;
    body.set_x(151);
    body.set_y(200);
    flat.physics.get_fht().update_fh(body);
    CHECK(body.fhid == 2);
    CHECK(body.onground);
    body.set_x(200);
    flat.physics.get_fht().update_fh(body);
    CHECK(body.fhid == 2);
    CHECK(body.onground);
}

TEST_CASE("Navigation walks connected footholds and slopes")
{
    World world({foothold(1, 0, 200, 150, 200, 0, 2), foothold(2, 150, 200, 300, 160, 1)});
    auto path = world.navigation.route(1, {50, 200}, {250, 173});
    REQUIRE(path);
    CHECK(path->back().to == 2);
    CHECK_FALSE(uses(*path, Navigation::CLIMB));
    CHECK_FALSE(world.navigation.route(0, {50, 200}, {250, 173}));
    CHECK_FALSE(world.navigation.route(1, {50, 200}, {1000, 200}));
}

TEST_CASE("Navigation route cost includes the final walk along a foothold")
{
    World world({foothold(1, 0, 200, 500, 200)});
    auto near = world.navigation.route(1, {50, 200}, {80, 200});
    auto far = world.navigation.route(1, {50, 200}, {250, 200});
    REQUIRE(near);
    REQUIRE(far);
    CHECK(world.navigation.travel_cost(*near, {50, 200}) < world.navigation.travel_cost(*far, {50, 200}));
}

TEST_CASE("Navigation jumps onto a reachable upper platform and rejects an impossible height")
{
    World world({foothold(1, 0, 200, 300, 200), foothold(2, 100, 150, 200, 150),
        foothold(3, 100, -100, 200, -100)});
    auto path = world.navigation.route(1, {50, 200}, {150, 150});
    REQUIRE(path);
    CHECK(uses(*path, Navigation::JUMP));
    CHECK(path->back().to == 2);
    CHECK_FALSE(world.navigation.route(1, {50, 200}, {150, -100}));
}

TEST_CASE("Navigation crosses a small gap but does not invent a long jump")
{
    World world({foothold(1, 0, 200, 150, 200), foothold(2, 200, 200, 350, 200), foothold(3, 700, 200, 850, 200)});
    auto path = world.navigation.route(1, {80, 200}, {250, 200});
    REQUIRE(path);
    CHECK(uses(*path, Navigation::JUMP));
    CHECK_FALSE(world.navigation.route(1, {80, 200}, {750, 200}));
}

TEST_CASE("Drops are directed and respect unreachable return paths")
{
    World world({foothold(1, 0, 100, 300, 100), foothold(2, 0, 400, 300, 400)});
    auto path = world.navigation.route(1, {150, 100}, {150, 400});
    REQUIRE(path);
    CHECK(uses(*path, Navigation::DROP));
    CHECK_FALSE(world.navigation.route(2, {150, 400}, {150, 100}));
}

TEST_CASE("Ropes and ladders connect platforms beyond jump height")
{
    for (const bool ladder : {false, true})
    {
        World world({foothold(1, 0, 400, 300, 400), foothold(2, 50, 100, 250, 100)}, {rope(1, 150, 100, 400, ladder)});
        auto path = world.navigation.route(1, {50, 400}, {200, 100});
        REQUIRE(path);
        CHECK(uses(*path, Navigation::CLIMB));
        CHECK(path->back().to == 2);
        CHECK(world.navigation.route(2, {200, 100}, {150, 400}));
    }
}

TEST_CASE("Navigation can jump to catch a hanging rope and jump off to a side platform")
{
    World world({foothold(1, 0, 400, 300, 400), foothold(2, 190, 130, 300, 130)}, {rope(1, 150, 100, 360)});
    auto path = world.navigation.route(1, {50, 400}, {250, 130});
    REQUIRE(path);
    CHECK(uses(*path, Navigation::CLIMB));
    CHECK(path->front().direction != 0);

    World unreachable({foothold(1, 0, 500, 300, 500), foothold(2, 190, 130, 300, 130)}, {rope(1, 150, 100, 360)});
    CHECK_FALSE(unreachable.navigation.route(1, {50, 500}, {250, 130}));
}

TEST_CASE("Changing jump stats invalidates routes and changes reachability")
{
    World world({foothold(1, 0, 200, 300, 200), foothold(2, 100, 90, 200, 90)});
    CHECK(world.navigation.matches(0.16f, 4.5f));
    CHECK_FALSE(world.navigation.route(1, {50, 200}, {150, 90}));
    CHECK_FALSE(world.navigation.matches(0.16f, 6.0f));
    world.navigation.reset(world.physics, world.map, 0.16f, 6.0f);
    CHECK(world.navigation.route(1, {50, 200}, {150, 90}));
}
