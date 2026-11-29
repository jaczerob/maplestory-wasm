#pragma once
#ifdef KITTY_TYPED_GAME
#include "interaction.pb.h"

#include <string>

namespace jrc::dialogue_style
{
    // NPC menu rows for an appearance style prompt: one #L option per style, numbered by the index
    // SelectDialogueStyle answers. A style without a name shows its ID.
    std::string menu(const kitty_game_v1_DialogueAppearanceStyle& style);
}
#endif
