#include <doctest/doctest.h>

#include <cstdint>
#include <utility>

#include "client/Net/Packets/GameplayPackets.h"

TEST_CASE("movement packet stance follows the server facing convention")
{
    using namespace jrc;

    for (const auto [facing_right, expected] : { std::pair{false, uint8_t{4}}, std::pair{true, uint8_t{5}} })
    {
        Movement movement(0, 0, 0, 0, Movement::stance_byte(4, facing_right), 1);
        const MovePlayerPacket packet(movement);
        CHECK(static_cast<uint8_t>(packet.data()[23]) == expected);
    }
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
