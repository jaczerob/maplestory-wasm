#include <algorithm>
#include <vector>
#include "support/assets.h"
#include "support/map_fixture.h"

#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Gameplay/MapleMap/MapDrops.h"
#include "client/Gameplay/Physics/Physics.h"
#include "client/Graphics/GraphicsGL.h"
#include "nlnx/nx.hpp"

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
}

namespace
{
    using namespace jrc;
    constexpr int16_t FLOOR = 400;

    // Drops on one floor, advanced in whole update steps.
    struct DropWorld
    {
        test_support::NxFile item{"Item.nx", nl::nx::item};
        test_support::NxFile strings{"String.nx", nl::nx::string};
        test_support::MapFixture fixture{{test_support::foothold(1, 0, FLOOR, 600, FLOOR)}};
        Physics physics{fixture.root()["foothold"]};
        MapDrops drops;

        DropWorld() { drops.init(); }

        // Mode 2 rests on the floor at once; mode 1 is still falling.
        void spawn(int32_t oid, int16_t x, int8_t mode = 2, int32_t id = 10, bool meso = true)
        {
            drops.spawn(DropSpawn(oid, id, meso, 0, {x, FLOOR}, {x, FLOOR}, 0, mode, false));
            wait(Constants::TIMESTEP);
        }

        void wait(int ms)
        {
            for (int elapsed = 0; elapsed < ms; elapsed += Constants::TIMESTEP)
                drops.update(physics);
        }

        // The oid claimed by a player standing at the centre of a drop placed at x.
        int32_t loot(int16_t x) { return drops.find_loot_at({static_cast<int16_t>(x + 16), FLOOR}).first; }
    };
}

TEST_CASE("Auto-loot claims a resting meso or item drop in reach")
{
    DropWorld world;
    world.spawn(1, 100);
    world.spawn(2, 300, 2, 2000000, false);
    // Midway between the drops neither is in reach, and a miss starts no interval.
    CHECK(world.loot(200) == 0);
    const auto meso = world.drops.find_loot_at({116, FLOOR});
    CHECK(meso.first == 1);
    CHECK(meso.second.x() == 100);
    world.wait(150);
    CHECK(world.loot(300) == 2);
}

TEST_CASE("Auto-loot sends one request per interval and none twice while one is pending")
{
    DropWorld world;
    world.spawn(1, 100);
    world.spawn(2, 104);
    // The closest drop goes first; the next waits out the 150 ms interval.
    CHECK(world.loot(100) == 1);
    world.wait(144);
    CHECK(world.loot(100) == 0);
    world.wait(8);
    CHECK(world.loot(100) == 2);
    // Both pending: nothing repeats until the first request lapses 1 s after it was sent.
    world.wait(152);
    CHECK(world.loot(100) == 0);
    world.wait(688);
    CHECK(world.loot(100) == 0);
    world.wait(8);
    CHECK(world.loot(100) == 1);
}

TEST_CASE("Auto-loot ignores falling, picked-up and expired drops")
{
    DropWorld world;
    world.spawn(1, 100, 1);
    CHECK(world.loot(100) == 0);
    world.wait(2000);
    CHECK(world.loot(100) == 1);

    world.spawn(2, 300);
    world.drops.remove(2, 0, nullptr);
    world.spawn(3, 500);
    world.drops.remove(3, 1, nullptr);
    world.wait(150);
    CHECK(world.loot(300) == 0);
    CHECK(world.loot(500) == 0);
}

TEST_CASE("Clearing the map forgets pending requests")
{
    DropWorld world;
    world.spawn(1, 100);
    CHECK(world.loot(100) == 1);
    world.drops.clear();
    world.spawn(1, 100);
    world.wait(150);
    CHECK(world.loot(100) == 1);
}

TEST_CASE("Pet auto-loot skips drops its filter refuses and claims the ones it accepts")
{
    DropWorld world;
    world.spawn(1, 100);
    world.spawn(2, 104, 2, 2000000, false);
    std::vector<int32_t> offered, oids;
    const auto items_only = [&](int32_t oid, int32_t item_id) {
        oids.push_back(oid);
        offered.push_back(item_id);
        return item_id != 0;
    };
    // The meso is refused and the item beside it is claimed; the filter saw both, the meso as zero.
    CHECK(world.drops.find_loot_at({118, FLOOR}, items_only).first == 2);
    CHECK(std::find(offered.begin(), offered.end(), 0) != offered.end());
    CHECK(std::find(offered.begin(), offered.end(), 2000000) != offered.end());
    std::sort(oids.begin(), oids.end());
    CHECK(oids == std::vector<int32_t>{1, 2});

    // Refusing everything claims nothing and starts no interval: an unfiltered search still loots the meso.
    world.wait(1000);
    CHECK(world.drops.find_loot_at({116, FLOOR}, [](int32_t, int32_t) { return false; }).first == 0);
    CHECK(world.drops.find_loot_at({116, FLOOR}).first == 1);
}

TEST_CASE("A sweeping pet finds the closest accepted drop within range on its owner's level without claiming it")
{
    DropWorld world;
    world.spawn(1, 300);
    world.spawn(2, 180);
    world.spawn(3, 40);
    world.spawn(4, 400, 1);
    const auto all = [](int32_t, int32_t) { return true; };
    const Point<int16_t> owner{216, FLOOR};
    // Drop 2's centre is 20 px away, drop 1's 100 and drop 3's 160; the falling drop 4 is not lootable.
    auto found = world.drops.find_loot_near(owner, 150, all);
    CHECK(found.first == 2);
    CHECK(found.second.x() == 196);
    // Nothing is claimed: the same search finds it again and a player still loots it.
    CHECK(world.drops.find_loot_near(owner, 150, all).first == 2);
    CHECK(world.drops.find_loot_near(owner, 150, [](int32_t oid, int32_t) { return oid != 2; }).first == 1);
    CHECK(world.drops.find_loot_near(owner, 100, [](int32_t oid, int32_t) { return oid == 1; }).first == 1);
    CHECK(world.drops.find_loot_near(owner, 99, [](int32_t oid, int32_t) { return oid == 1; }).first == 0);
    CHECK(world.drops.find_loot_near(owner, 150, [](int32_t, int32_t) { return false; }).first == 0);
    // Another level is out of reach.
    CHECK(world.drops.find_loot_near({216, FLOOR - 100}, 150, all).first == 0);
    CHECK(world.drops.find_loot_near({216, FLOOR - 20}, 150, all).first == 2);
    CHECK(world.loot(180) == 2);
}
