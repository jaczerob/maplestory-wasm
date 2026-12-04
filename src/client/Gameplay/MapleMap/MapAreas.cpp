#include "MapAreas.h"

#include "../../Constants.h"
#include "../../Data/SkillData.h"

#include <cmath>

namespace jrc
{
    namespace
    {
        // Spacing of a multi-tile area's grid, like the v83 mist cloud placement.
        constexpr int16_t STEP_X = 70, STEP_Y = 55;
    }

    // One tile stands on the area's bottom centre; several fill the area on a grid, cycling through the tiles.
    void MapAreas::add(int32_t oid, int32_t skill, Rectangle<int16_t> bounds, int32_t remaining_ms)
    {
        if (remaining_ms <= 0) return remove(oid);
        std::vector<Animation> art;
        for (const auto tile : SkillData::source(skill)["tile"]) art.emplace_back(tile);
        Area area{{}, remaining_ms};
        if (art.size() == 1)
            area.tiles.emplace_back(art.front(), Point<int16_t>(bounds.get_horizontal().center(), bounds.b()));
        else if (!art.empty())
            for (int16_t y = bounds.t() + STEP_Y / 2; y <= bounds.b(); y += STEP_Y)
                for (int16_t x = bounds.l() + STEP_X / 2; x <= bounds.r(); x += STEP_X)
                    area.tiles.emplace_back(art[area.tiles.size() % art.size()], Point<int16_t>(x, y));
        areas.insert_or_assign(oid, std::move(area));
    }

    void MapAreas::update()
    {
        for (auto it = areas.begin(); it != areas.end();)
        {
            for (auto& tile : it->second.tiles) tile.first.update();
            it->second.remaining -= Constants::TIMESTEP;
            it = it->second.remaining <= 0 ? areas.erase(it) : std::next(it);
        }
    }

    void MapAreas::draw(double viewx, double viewy, float alpha) const
    {
        const Point<int16_t> view(static_cast<int16_t>(std::lround(viewx)), static_cast<int16_t>(std::lround(viewy)));
        for (const auto& [oid, area] : areas)
            for (const auto& [animation, at] : area.tiles) animation.draw(DrawArgument(at + view), alpha);
    }

    size_t MapAreas::tiles(int32_t oid) const
    {
        const auto found = areas.find(oid);
        return found == areas.end() ? 0 : found->second.tiles.size();
    }
}
