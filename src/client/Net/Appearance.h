#pragma once
#include "Login.h"

#include "session.pb.h"

namespace jrc::game
{
    // The client look of a wire appearance: equipped slots -1..-99 and cash slots -101..-199, the cash item
    // masking the regular one in the same slot.
    LookEntry look_entry(const kitty_game_v1_CharacterAppearance& appearance);
}
