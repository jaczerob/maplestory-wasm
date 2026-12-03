#pragma once
#include <cstdint>

#include "field_state.pb.h"

namespace jrc::seating
{
    // Shown when the server refuses to seat the player.
    inline constexpr const char* REFUSED = "You cannot sit down right now.";

    // Portable chairs the server seats (gamewire MinChairItemID-MaxChairItemID).
    constexpr bool usable_chair(int32_t item_id) { return item_id >= 3010000 && item_id <= 3011000; }

    // Asks the typed server for the nearest authored seat.
    void sit();
    // Asks the typed server to seat the player on a held portable chair.
    void chair(int32_t item_id);
    // Asks the typed server to stand the seated player.
    void stand();

    // The portable chair an actor sits on, or zero for a map seat or standing.
    inline int32_t chair_of(const kitty_game_v1_FieldActor& actor)
    {
        return actor.has_seat && actor.seat.which_seat == kitty_game_v1_ActorSeat_chair_item_id_tag ? actor.seat.seat.chair_item_id : 0;
    }
}
