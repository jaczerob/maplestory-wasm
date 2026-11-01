#pragma once

#include "../../Template/Point.h"
#include "nlnx/node.hpp"
#include <vector>

namespace jrc
{
    struct MiniMapSegment
    {
        Point<int16_t> from;
        Point<int16_t> to;
        bool rope;
    };

    std::vector<MiniMapSegment> minimap_terrain(nl::node map, Point<int16_t> center,
        int scale, Point<int16_t> dimensions);
}
