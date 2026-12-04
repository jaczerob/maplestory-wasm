#pragma once
#include "../Character/MapleStat.h"

#include "skills.pb.h"

#include <cstdint>
#include <vector>

// D06 and D07 owner actions: Auto-Assign AP, buff cancel and cash item effects.
namespace jrc::field_actions
{
    // The wire stat of an AP target; UNSPECIFIED for stats that take no AP.
    kitty_game_v1_AbilityStat ability_stat(Maplestat::Id stat);

    // The wire's largest AP grant.
    inline constexpr int32_t MAX_GRANT = 32'767;

    // The primary stat of a job's branch (warrior, magician, bowman, thief, pirate, their Cygnus and Aran
    // counterparts); Maplestat::LENGTH for beginners and GMs, which Auto-Assign leaves alone.
    Maplestat::Id primary_stat(int32_t job);

    struct Grant
    {
        Maplestat::Id stat;
        int32_t amount;
        bool operator==(const Grant& other) const { return stat == other.stat && amount == other.amount; }
    };
    // The owner's level and base stats that Auto-Assign reads.
    struct Base
    {
        int32_t level = 0, str = 0, dex = 0, luk = 0;
    };
    // v83 Auto-Assign by Cosmic's level targets (equipment ignored): the secondary stat rises to its target,
    // the rest of the AP, at most MAX_GRANT in all, goes to the primary stat. Zero grants are left out.
    std::vector<Grant> distribute(int32_t job, const Base& base, int32_t ap);
    // Sends the distribution; false when nothing was sent.
    bool auto_assign(int32_t job, const Base& base, int32_t ap);

    // Cancels the owner's buff from source: a skill ID, or a negated item ID (the buff list's item keys).
    void cancel_buff(int32_t source);

    // Cash effect items (501xxxx) loop an effect around their owner (v83 USE_ITEMEFFECT).
    constexpr bool effect_item(int32_t item_id) { return item_id / 10'000 == 501; }
    // Shows item_id's effect on the owner, or clears it when it is already shown.
    void toggle_item_effect(int32_t item_id);
}
