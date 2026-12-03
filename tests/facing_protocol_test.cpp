#include <doctest/doctest.h>

#include <cstdint>
#include <utility>

#include "client/Gameplay/Movement.h"

TEST_CASE("stance byte follows the server facing convention")
{
    using jrc::Movement;

    for (const auto [facing_right, expected] : { std::pair{false, uint8_t{4}}, std::pair{true, uint8_t{5}} })
    {
        const Movement movement(0, 0, 0, 0, Movement::stance_byte(4, facing_right), 1);
        CHECK(movement.newstate == expected);
    }
    CHECK(Movement::stance_byte(6, false) == 6);
    CHECK(Movement::stance_byte(6, true) == 7);
}

TEST_CASE("received stance preserves its base state and decodes facing")
{
    bool facing_right = true;
    CHECK(jrc::Movement::state_from_stance(4, facing_right) == 4);
    CHECK(facing_right == false);

    CHECK(jrc::Movement::state_from_stance(5, facing_right) == 4);
    CHECK(facing_right == true);

    CHECK(jrc::Movement::state_from_stance(6, facing_right) == 6);
    CHECK(facing_right == false);

    CHECK(jrc::Movement::state_from_stance(7, facing_right) == 6);
    CHECK(facing_right == true);
}
