#include "MobBuffs.h"

#include "MobSkillBook.h"

#include <algorithm>
#include <limits>

namespace jrc::mob_buffs
{
    int32_t touch_attack(int32_t watk, const std::vector<Buff>& buffs)
    {
        const auto up = std::find_if(buffs.begin(), buffs.end(), [](const Buff& b) { return b.weapon_attack; });
        if (up == buffs.end()) return watk;
        const bool percent = up->skill_id >= 100 && up->skill_id <= 113;
        const int64_t attack = percent ? int64_t{watk} * up->value / 100 : int64_t{watk} + up->value;
        return static_cast<int32_t>(std::clamp<int64_t>(attack, 0, std::numeric_limits<int32_t>::max()));
    }

    nl::node art(int32_t skill_id, int32_t level)
    {
        if (const auto art = mob_skills::level_node(skill_id, level)["mob"]) return art;
        return mob_skills::level_node(skill_id, 1)["mob"];
    }
}
