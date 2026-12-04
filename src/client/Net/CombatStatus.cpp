#include "CombatStatus.h"

#include <algorithm>

namespace jrc::combat_status
{
    std::vector<mob_buffs::Buff> mob_buffs(const kitty_game_v1_FieldMob& mob)
    {
        std::vector<mob_buffs::Buff> buffs;
        for (pb_size_t i = 0; i < mob.statuses_count; ++i)
        {
            const auto& status = mob.statuses[i];
            buffs.push_back({status.source_skill_id, status.value,
                status.kind == kitty_game_v1_MobStatusKind_MOB_STATUS_KIND_WEAPON_ATTACK_UP});
        }
        return buffs;
    }

    OwnerAilments::State owner_ailments(const kitty_game_v1_OwnerSkills& skills, const int16_t* seducer_x, int16_t owner_x,
        bool facing_right)
    {
        OwnerAilments::State state;
        for (pb_size_t i = 0; i < skills.ailments_count; ++i)
        {
            const auto& ailment = skills.ailments[i];
            switch (ailment.kind)
            {
            case kitty_game_v1_AilmentKind_AILMENT_KIND_STUN: state.stun = true; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_CONFUSE: state.confuse = true; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_WEAKEN: state.weaken = true; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_DARKNESS: state.darkness = true; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_SEAL: state.seal = true; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW: state.slow = ailment.has_value ? ailment.value : 0; break;
            case kitty_game_v1_AilmentKind_AILMENT_KIND_SEDUCE:
                state.seduce = seducer_x ? (*seducer_x < owner_x ? -1 : 1) : (facing_right ? 1 : -1);
                break;
            default: break;
            }
        }
        return state;
    }

    int32_t battleship_max_hp(int32_t rank, int32_t level)
    {
        return static_cast<int32_t>(std::min<int64_t>(65535, 400LL * rank + 200LL * std::max(0, level - 120)));
    }

    float battleship_spent(uint32_t hp, int32_t rank, int32_t level)
    {
        const int32_t max = battleship_max_hp(rank, level);
        return max > 0 ? std::clamp(1.0f - static_cast<float>(hp) / max, 0.0f, 1.0f) : 0.0f;
    }
}
