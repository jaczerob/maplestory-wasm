#pragma once
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_player_info.pb.h"
#endif

namespace jrc::player_info
{
    // Character inspection and fame exist on the typed wire only; the v83 build has no player menu.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif

    // Requests a same-field character's profile; false when nothing was sent.
    bool request(int32_t character_id);
    // Raises or drops a same-field character's fame; false when nothing was sent or one is pending.
    bool give_fame(int32_t character_id, bool raise);

#ifdef KITTY_TYPED_GAME
    // Player-facing text for a FameResult.
    std::string fame_text(const kitty_game_v1_FameResult& result);
    // Minimal profile lines shown until the character info window exists.
    std::string summary(const kitty_game_v1_CharacterInfo& info);
#endif
}
