#pragma once
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "owner_social.pb.h"
#endif

namespace jrc::buddy
{
    // The buddy list exists on the typed wire only; the v83 build hides the Buddies tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;

    // The v83 group of buddies added without one.
    inline const std::string DEFAULT_GROUP = "Default Group";

    // Buddy commands: the request sequence, zero when nothing was sent. BuddyCommandResult reaches
    // UIBuddyList::result; the list itself changes through SocialState.
    uint64_t add(const std::string& name, const std::string& group);
    uint64_t accept(int32_t cid);
    uint64_t decline(int32_t cid);
    uint64_t remove(int32_t cid);

    // Player-facing text for a refused BuddyCommandResult.
    inline std::string refusal_text(kitty_game_v1_BuddyOutcome outcome)
    {
        switch (outcome) {
        case kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_LIST_FULL:
            return "Your buddy list is full.";
        case kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_TARGET_LIST_FULL:
            return "That character's buddy list is full.";
        case kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_FOUND:
            return "No character has that name.";
        case kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NO_REQUEST:
            return "That buddy request is no longer pending.";
        case kitty_game_v1_BuddyOutcome_BUDDY_OUTCOME_NOT_LISTED:
            return "That character is not on your buddy list.";
        default:
            return "The buddy list could not be changed.";
        }
    }
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
