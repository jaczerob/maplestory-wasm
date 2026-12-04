#pragma once
#include "../../Graphics/Animation.h"
#include "../../Template/Rectangle.h"

#include "nlnx/node.hpp"

#include <unordered_map>
#include <utility>
#include <vector>

namespace jrc
{
    // Timed ground areas such as Poison Mist, drawn from their skill's `tile` animations.
    class MapAreas
    {
    public:
        // Adds or replaces an area covering bounds with tile art for remaining_ms; zero or less adds nothing.
        void add(int32_t oid, nl::node tile, Rectangle<int16_t> bounds, int32_t remaining_ms);
        void remove(int32_t oid) { areas.erase(oid); }
        void clear() { areas.clear(); }
        void update();
        void draw(double viewx, double viewy, float alpha) const;

        bool contains(int32_t oid) const { return areas.count(oid) > 0; }
        size_t size() const { return areas.size(); }
        // Number of tile animations the area draws.
        size_t tiles(int32_t oid) const;

    private:
        struct Area
        {
            std::vector<std::pair<Animation, Point<int16_t>>> tiles;
            int32_t remaining;
        };

        std::unordered_map<int32_t, Area> areas;
    };
}
