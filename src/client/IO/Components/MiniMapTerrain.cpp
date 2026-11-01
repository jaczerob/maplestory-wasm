#include "MiniMapTerrain.h"

#include <algorithm>

namespace jrc
{
    std::vector<MiniMapSegment> minimap_terrain(nl::node map, Point<int16_t> center,
        int scale, Point<int16_t> dimensions)
    {
        std::vector<MiniMapSegment> result;
        if (scale <= 0 || dimensions.x() <= 0 || dimensions.y() <= 0)
            return result;
        const auto add = [&](int x1, int y1, int x2, int y2, bool rope)
        {
            x1 = (x1 + center.x()) / scale;
            x2 = (x2 + center.x()) / scale;
            y1 = (y1 + center.y()) / scale;
            y2 = (y2 + center.y()) / scale;
            if (std::max(x1, x2) < 0 || std::min(x1, x2) >= dimensions.x() ||
                std::max(y1, y2) < 0 || std::min(y1, y2) >= dimensions.y())
                return;
            result.push_back({{static_cast<int16_t>(std::clamp(x1, 0, dimensions.x() - 1)),
                static_cast<int16_t>(std::clamp(y1, 0, dimensions.y() - 1))},
                {static_cast<int16_t>(std::clamp(x2, 0, dimensions.x() - 1)),
                static_cast<int16_t>(std::clamp(y2, 0, dimensions.y() - 1))}, rope});
        };
        for (auto layer : map["foothold"])
            for (auto group : layer)
                for (auto foothold : group)
                    add(foothold["x1"], foothold["y1"], foothold["x2"], foothold["y2"], false);
        for (auto rope : map["ladderRope"])
            add(rope["x"], rope["y1"], rope["x"], rope["y2"], true);
        return result;
    }
}
