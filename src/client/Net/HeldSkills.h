#pragma once
#include <cstdint>

namespace jrc::held_skills
{
    // Continuous holds fire pulses while their key is down: Hurricane, Storm Bringer and Rapid Fire.
    constexpr bool continuous(int32_t skill_id) { return skill_id == 3121004 || skill_id == 13111002 || skill_id == 5221004; }
    // Skills the typed server holds while their key is down: Big Bang, grenade and Corkscrew Blow charges, and
    // continuous holds.
    constexpr bool held(int32_t skill_id)
    {
        return continuous(skill_id) || skill_id == 2121001 || skill_id == 2221001 || skill_id == 2321001 || skill_id == 5201002 ||
            skill_id == 14111006 || skill_id == 5101004 || skill_id == 15101003;
    }
    // Updates between continuous pulses: 15 x 8 ms stays above the server's 100 ms pulse spacing.
    constexpr int PULSE_TICKS = 15;
}
