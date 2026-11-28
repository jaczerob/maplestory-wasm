#include "Chair.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <string>

namespace jrc
{
    namespace
    {
        // Art with pos 1 is authored against a point this far above the feet: the frame bottoms of the pos 1
        // chairs in Install/0301.img rest 48-53 px below it. Art without pos is anchored at the feet.
        constexpr int16_t RAISED_ANCHOR = 52;
    }

    Chair::Chair(int32_t id) : item_id(id)
    {
        const std::string name = "0" + std::to_string(id);
        nl::node src = nl::nx::item["Install"][name.substr(0, 4) + ".img"][name];
        for (const char* layer : {"effect", "effect2"})
            if (nl::node art = src[layer])
                layers.push_back({art, {0, static_cast<int16_t>(art["pos"].get_integer() == 1 ? -RAISED_ANCHOR : 0)},
                                  art["z"].get_integer() >= 0});
    }

    void Chair::update()
    {
        for (auto& layer : layers) layer.animation.update();
    }

    void Chair::draw(bool front, Point<int16_t> feet, bool flip, float alpha) const
    {
        for (const auto& layer : layers)
            if (layer.front == front) layer.animation.draw({feet + layer.shift, flip}, alpha);
    }
}
