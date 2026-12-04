#pragma once
#include "../Character/OwnerAilments.h"
#include "../Gameplay/MapleMap/MobBuffs.h"

#include "field_state.pb.h"
#include "skills.pb.h"

#include <cstdint>
#include <vector>

// Maps typed mob statuses, owner ailments and Battleship durability to the client (D13).
namespace jrc::combat_status
{
    // The Battleship skill whose buff icon shows the ship's durability.
    inline constexpr int32_t BATTLESHIP = 5221006;

    // A field mob's published statuses.
    std::vector<mob_buffs::Buff> mob_buffs(const kitty_game_v1_FieldMob& mob);
    // The owner's ailments; Seduce walks toward the caster's x when known, else the way the owner faces.
    OwnerAilments::State owner_ailments(const kitty_game_v1_OwnerSkills& skills, const int16_t* seducer_x, int16_t owner_x,
        bool facing_right);
    // Cosmic's ship durability at a skill rank and character level, at most the v83 slot's 65535.
    int32_t battleship_max_hp(int32_t rank, int32_t level);
    // The share of the ship's durability lost, 0 to 1.
    float battleship_spent(uint32_t hp, int32_t rank, int32_t level);
}
