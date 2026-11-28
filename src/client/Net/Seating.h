#pragma once
#include <cstdint>

#ifdef KITTY_TYPED_GAME
#include "field_state.pb.h"
#endif

namespace jrc::seating
{
#ifdef KITTY_TYPED_GAME
    // The typed server seats the player and answers with a movement reset.
    constexpr bool local = false;
#else
    // The v83 build seats the player itself and sends no seat request.
    constexpr bool local = true;
#endif
    // Shown when the server refuses to seat the player.
    inline constexpr const char* REFUSED = "You cannot sit down right now.";

    // Portable chairs the typed server seats (gamewire MinChairItemID-MaxChairItemID); none in the v83 build.
    constexpr bool usable_chair(int32_t item_id) { return !local && item_id >= 3010000 && item_id <= 3011000; }

    // Asks the typed server for the nearest authored seat.
    void sit();
    // Asks the typed server to seat the player on a held portable chair.
    void chair(int32_t item_id);
    // Asks the typed server to stand the seated player.
    void stand();

#ifdef KITTY_TYPED_GAME
    // The portable chair an actor sits on, or zero for a map seat or standing.
    inline int32_t chair_of(const kitty_game_v1_FieldActor& actor)
    {
        return actor.has_seat && actor.seat.which_seat == kitty_game_v1_ActorSeat_chair_item_id_tag ? actor.seat.seat.chair_item_id : 0;
    }
#endif
}
