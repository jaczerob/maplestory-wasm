#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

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
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
