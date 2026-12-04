#pragma once
#include "nlnx/node.hpp"

#include <cstdint>
#include <vector>

// Mob skill statuses as they change a mob's touch attack and look (D13).
namespace jrc::mob_buffs
{
    // One published mob status; skill_id is its MobSkill.img type when a mob skill caused it.
    struct Buff
    {
        int32_t skill_id = 0, value = 0;
        bool weapon_attack = false;
    };

    // The touch attack under a weapon attack up: types 100-113 multiply by value%, later ones add it.
    int32_t touch_attack(int32_t watk, const std::vector<Buff>& buffs);
    // The persistent MobSkill.img `mob` art of a skill at level, else at level 1; empty when it has none.
    nl::node art(int32_t skill_id, int32_t level);
}
