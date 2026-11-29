#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifdef KITTY_TYPED_GAME
#include "owner_social.pb.h"
#endif

namespace jrc::family
{
    // Families exist on the typed wire only; the v83 build hides the Family tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
    // Juniors one senior may have, as the domain allows.
    inline constexpr int32_t MAX_JUNIORS = 2;
    // Wire bounds in bytes.
    inline constexpr size_t NAME_LIMIT = 13, PRECEPTS_LIMIT = 200;

    // Family commands: the request sequence, zero when nothing was sent. FamilyCommandResult prints a status line
    // and reaches UIFamily::result; the chart itself changes through SocialState.
    uint64_t create();
    uint64_t invite(const std::string& name);
    uint64_t answer(int32_t senior_id, bool accept);
    uint64_t leave();
    uint64_t set_precepts(const std::string& precepts);

    // A pedigree member's place relative to the owner.
    enum class Relation { OWNER, LEADER, GRAND_SENIOR, SENIOR, CO_JUNIOR, JUNIOR, GRAND_JUNIOR, MEMBER };
    Relation relation(const kitty_game_v1_FamilyState& family, const kitty_game_v1_FamilyMember& member, int32_t owner);
    // The member with this id in the pedigree, or null.
    const kitty_game_v1_FamilyMember* find(const kitty_game_v1_FamilyState& family, int32_t id);
    int32_t juniors(const kitty_game_v1_FamilyState& family, int32_t owner);

    // F23 rules as the domain applies them: anyone outside a family or with a free junior seat invites; the
    // leader sets the precepts and cannot leave.
    bool may_invite(const kitty_game_v1_OwnerFamily& state, int32_t owner);
    bool may_leave(const kitty_game_v1_OwnerFamily& state, int32_t owner);
    bool may_set_precepts(const kitty_game_v1_OwnerFamily& state, int32_t owner);

    // F23 entitlements by id: each costs current reputation and works once a day.
    struct Entitlement { const char* name; int32_t cost; const char* description; };
    inline constexpr int32_t REUNION = 0, SUMMON = 1, BONDING = 4, PARTY_DROP = 9, PARTY_EXP = 10;
    inline constexpr std::array<Entitlement, 11> ENTITLEMENTS{{
        {"Family Reunion", 300, "Teleport to a family member on this channel."},
        {"Summon Family", 500, "Summon a family member on this channel to your map."},
        {"My Drop Rate 1.5x (15 min)", 700, "Your drop rate rises by half for 15 minutes."},
        {"My EXP 1.5x (15 min)", 800, "Your EXP rises by half for 15 minutes."},
        {"Family Bonding (30 min)", 1000, "You and your online juniors get 2x EXP and drops. Needs six juniors online."},
        {"My Drop Rate 2x (15 min)", 1200, "Your drop rate doubles for 15 minutes."},
        {"My EXP 2x (15 min)", 1500, "Your EXP doubles for 15 minutes."},
        {"My Drop Rate 2x (30 min)", 2000, "Your drop rate doubles for 30 minutes."},
        {"My EXP 2x (30 min)", 2500, "Your EXP doubles for 30 minutes."},
        {"My Party Drop Rate 2x (30 min)", 4000, "Your party on this map gets 2x drops for 30 minutes."},
        {"My Party EXP 2x (30 min)", 5000, "Your party on this map gets 2x EXP for 30 minutes."}}};
    // Reunion and summon name a family member; the others name nobody.
    constexpr bool targeted(int32_t id) { return id == REUNION || id == SUMMON; }
    bool used_today(const kitty_game_v1_FamilyState& family, int32_t id);
    // In a family, unused today and affordable from the owner's current reputation.
    bool may_use(const kitty_game_v1_OwnerFamily& state, int32_t owner, int32_t id);
    // Entitlement and summon commands, as above; target is the member's name for reunion and summon.
    uint64_t use(int32_t id, const std::string& target = {});
    uint64_t answer_summon(int32_t inviter_id, bool accept);

    // The owner's unexpired rates ("EXP 150%"), own before party, with their expiry.
    struct ActiveRate { std::string label; int64_t expires_ms; };
    std::vector<ActiveRate> active_rates(const kitty_game_v1_OwnerFamily& state, int64_t now);
    // Wall-clock Unix milliseconds, as rate expiries are given.
    int64_t now_ms();
    // "Name summons you to their map."
    std::string summon_text(const kitty_game_v1_FamilySummon& summon);
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
