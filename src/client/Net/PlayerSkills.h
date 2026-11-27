#pragma once
#include "../Character/MapleStat.h"
#include <cstdint>

namespace jrc::player_skills
{
    // Uses a learned non-attack skill. The typed wire omits `level`; the server resolves it.
    void use(int32_t skill_id, int32_t level);
    // Spends one ability point on `stat`.
    void spend_ap(Maplestat::Id stat);
    // Spends one skill point on `skill_id`.
    void spend_sp(int32_t skill_id);
}
