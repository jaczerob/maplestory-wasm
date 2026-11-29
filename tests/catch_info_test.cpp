#include <doctest/doctest.h>

#include "support/map_fixture.h"

#include "client/Net/SpecialItems.h"
#include "nlnx/nx.hpp"

using namespace jrc;

namespace
{
    constexpr int32_t NET = 2270002, PERFUME = 2270000, TARGET_MOB = 9300157;

    // Item.wz catch items shaped like the v83 assets: a net for one monster and a perfume missing its info.
    test_support::MapNode catch_items()
    {
        test_support::MapNode net{"02270002", 0, {{"info", 0, {{"mob", TARGET_MOB}, {"left", -70}, {"right", 70},
            {"top", -100}, {"bottom", 20}, {"create", 4031868}}}}};
        test_support::MapNode perfume{"02270000", 0, {{"spec", 0, {{"time", 1}}}}};
        return {"", 0, {{"Consume", 0, {{"0227.img", 0, {net, perfume}}}}}};
    }

    struct Fixture
    {
        test_support::NxFixture items{catch_items()};
        Fixture() { nl::nx::item = items.root(); }
        ~Fixture() { nl::nx::item = {}; }
    };
}

TEST_CASE("Catch info reads the target monster and the catch area around the owner")
{
    Fixture fixture;
    const auto net = special_items::catch_info(NET);
    CHECK(net.mob_id == TARGET_MOB);
    CHECK(net.range == Rectangle<int16_t>(-70, 70, -100, 20));
}

TEST_CASE("Items without catch info, missing items and other prefixes have no target")
{
    Fixture fixture;
    for (int32_t id : {PERFUME, 2270001, 2279999, 2000000, 4031868, 0, -NET})
        CHECK(special_items::catch_info(id).mob_id == 0);
}
