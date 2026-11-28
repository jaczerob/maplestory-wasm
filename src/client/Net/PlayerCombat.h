#pragma once
#include "../Character/Player.h"

namespace jrc::player_combat
{
    // Reports touch damage the client predicted from one mob.
    void touched(const MobAttackResult& result);
    // Dies and offers revival at zero HP; revives above it.
    void apply_hp(Player& player);
    // Freezes the player and offers revival, or revives it and closes the prompt.
    void set_dead(Player& player, bool dead);
    // Shows the death prompt whose OK asks the server to revive.
    void offer_revive(Player& player);
}
