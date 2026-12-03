#pragma once
#include <cstdint>

namespace jrc::reactors
{
    // Requests a hit on one reactor.
    void hit(int32_t oid, int16_t stance, int32_t skill);
}
