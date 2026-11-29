#include "SpecialItems.h"

#include "nlnx/nx.hpp"

#include <string>

namespace jrc::special_items
{
    // Item.wz Consume/0227.img/<id>/info: the target `mob` and the left, right, top and bottom of the catch area.
    CatchInfo catch_info(int32_t item_id)
    {
        if (!catch_item(item_id)) return {};
        const auto info = nl::nx::item["Consume"]["0" + std::to_string(item_id / 10000) + ".img"]
            ["0" + std::to_string(item_id)]["info"];
        const auto edge = [&info](const char* name) { return static_cast<int16_t>(info[name].get_integer()); };
        return {static_cast<int32_t>(info["mob"].get_integer()), {edge("left"), edge("right"), edge("top"), edge("bottom")}};
    }
}
