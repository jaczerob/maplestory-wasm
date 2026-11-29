#include "DialogueStyle.h"

#ifdef KITTY_TYPED_GAME
#include "../Character/Look/Body.h"
#include "../Character/Look/Face.h"
#include "../Character/Look/Hair.h"

namespace jrc::dialogue_style
{
    namespace
    {
        std::string name(kitty_game_v1_AppearanceStyleTarget target, int32_t id)
        {
            switch (target) {
            case kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_SKIN: return Body::skin_name(id);
            case kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_FACE: return Face::name_of(id);
            default: return Hair::name_of(id);
            }
        }
    }

    std::string menu(const kitty_game_v1_DialogueAppearanceStyle& style)
    {
        std::string rows;
        for (pb_size_t i = 0; i < style.style_ids_count; ++i) {
            const int32_t id = style.style_ids[i];
            const std::string label = name(style.target, id);
            rows += "\r\n#L" + std::to_string(i) + "#" + (label.empty() ? std::to_string(id) : label) + "#l";
        }
        return rows;
    }
}
#endif
