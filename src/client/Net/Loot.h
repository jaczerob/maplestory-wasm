#pragma once
#include "../Template/Point.h"

#include <cstdint>

namespace jrc::loot
{
    // Requests the touched drop; the legacy wire also echoes the player's position.
    void pick_up(int32_t oid, Point<int16_t> position);
}
