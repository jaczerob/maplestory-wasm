#pragma once
#include <cstdint>

namespace jrc::reactors
{
    // Requests a hit on one reactor; the legacy wire also echoes the attacker's x.
    void hit(int32_t oid, int16_t charx, int16_t stance, int32_t skill);
}
