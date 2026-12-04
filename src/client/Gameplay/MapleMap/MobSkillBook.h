#pragma once
#include "nlnx/node.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace jrc::mob_skills
{
    // One Mob.wz info/skill entry with its MobSkill.img reuse interval and HP threshold.
    struct Skill
    {
        int32_t id = 0, level = 0;
        // Names the mob's skill<action> animation.
        int32_t action = 1;
        int32_t interval_ms = 0, hp = 100;
        // Steady milliseconds when the skill can be cast again.
        int64_t ready_at = 0;
    };

    // The MobSkill.img level node of a skill.
    nl::node level_node(int32_t id, int32_t level);
    // Reads a mob's info node; entries without a MobSkill.img level are skipped.
    std::vector<Skill> load(nl::node info);
    // A random skill ready at now_ms whose HP threshold the mob is at or under, or -1; pick(n) returns 0..n-1.
    int choose(const std::vector<Skill>& skills, int64_t now_ms, int hp_percent, const std::function<size_t(size_t)>& pick);
    // Steady clock milliseconds.
    int64_t now_ms();
}
