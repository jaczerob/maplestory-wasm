#pragma once

#include "../../../IO/Keyboard.h"
#include "../../InPacket.h"

namespace jrc
{
    struct ExtendedQuickslotResponse
    {
        uint8_t status;
        Keyboard::Quickslots keys;
    };

    ExtendedQuickslotResponse parse_extended_quickslots(InPacket& recv);
}
