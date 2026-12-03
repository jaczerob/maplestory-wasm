#include <doctest/doctest.h>

#include "client/Gameplay/Combat/Attack.h"

TEST_CASE("Only basic close attacks intersecting reactor bounds send hits")
{
    jrc::Attack attack;
    attack.type = jrc::Attack::CLOSE;
    attack.origin = {100, 50};
    attack.range = {10, 40, -15, 15};
    attack.toleft = true;

    CHECK(attack.hits_reactor({138, 142, 45, 55}));
    CHECK_FALSE(attack.hits_reactor({145, 150, 45, 55}));

    attack.toleft = false;
    CHECK(attack.hits_reactor({60, 65, 45, 55}));
    CHECK_FALSE(attack.hits_reactor({50, 55, 45, 55}));

    attack.type = jrc::Attack::RANGED;
    CHECK_FALSE(attack.hits_reactor({138, 142, 45, 55}));

    attack.type = jrc::Attack::CLOSE;
    attack.skill = 1000;
    CHECK_FALSE(attack.hits_reactor({138, 142, 45, 55}));
}
