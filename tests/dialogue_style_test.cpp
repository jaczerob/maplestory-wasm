#include <doctest/doctest.h>

#include "client/Net/DialogueStyle.h"

#include <string>
#include <vector>

using namespace jrc;

namespace
{
    std::string menu(kitty_game_v1_AppearanceStyleTarget target, std::vector<int32_t> ids)
    {
        kitty_game_v1_DialogueAppearanceStyle style{};
        style.target = target;
        style.style_ids = ids.data();
        style.style_ids_count = static_cast<pb_size_t>(ids.size());
        return dialogue_style::menu(style);
    }
}

TEST_CASE("skin styles are numbered by index and keep order and duplicates")
{
    CHECK(menu(kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_SKIN, {3, 0, 3}) ==
        "\r\n#L0#Pale#l\r\n#L1#Light#l\r\n#L2#Pale#l");
}

TEST_CASE("styles without a name show their ID")
{
    // Skin 6 and 255 are unnamed; without String.wz loaded no hair or face has a name.
    CHECK(menu(kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_SKIN, {6, 255}) == "\r\n#L0#6#l\r\n#L1#255#l");
    CHECK(menu(kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_HAIR, {30000, 30030}) ==
        "\r\n#L0#30000#l\r\n#L1#30030#l");
    CHECK(menu(kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_FACE, {20000}) == "\r\n#L0#20000#l");
}

TEST_CASE("an empty style list has no rows")
{
    CHECK(menu(kitty_game_v1_AppearanceStyleTarget_APPEARANCE_STYLE_TARGET_HAIR, {}).empty());
}
