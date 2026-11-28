#pragma once

namespace jrc::seating
{
#ifdef KITTY_TYPED_GAME
    // The typed server seats the player and answers with a movement reset.
    constexpr bool local = false;
#else
    // The v83 build seats the player itself and sends no seat request.
    constexpr bool local = true;
#endif
    // Asks the typed server for the nearest authored seat.
    void sit();
}
