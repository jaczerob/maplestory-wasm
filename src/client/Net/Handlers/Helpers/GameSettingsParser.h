#pragma once

#include "../../../Configuration.h"
#include "../../InPacket.h"

namespace jrc
{
    GameSettings parse_game_settings(InPacket& recv);
}
