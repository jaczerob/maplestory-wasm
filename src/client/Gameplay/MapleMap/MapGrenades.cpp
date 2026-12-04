#include "MapGrenades.h"

#include "../../Data/SkillData.h"

#include <cmath>

namespace jrc
{
    void MapGrenades::checkpoint(const State& state)
    {
        const auto found = balls.find(state.oid);
        if (found == balls.end()) balls.emplace(state.oid, Shown{Animation(SkillData::source(state.skill)["ball"]), state});
        else found->second.state = state;
    }

    void MapGrenades::detonate(const State& state)
    {
        balls.erase(state.oid);
        const auto hit = SkillData::source(state.skill)["hit"]["0"];
        if (hit) blasts.push_back({Animation(hit), state});
    }

    void MapGrenades::clear()
    {
        balls.clear();
        blasts.clear();
    }

    void MapGrenades::update()
    {
        for (auto& [oid, ball] : balls) ball.animation.update();
        blasts.remove_if([](Shown& blast) { return blast.animation.update(); });
    }

    void MapGrenades::draw(double viewx, double viewy, float alpha) const
    {
        const auto show = [&](const Shown& shown) {
            const auto& at = shown.state.position;
            const Point<int16_t> position(static_cast<int16_t>(std::lround(at.x() + viewx)),
                static_cast<int16_t>(std::lround(at.y() + viewy)));
            shown.animation.draw(DrawArgument(position, !shown.state.left), alpha);
        };
        for (const auto& [oid, ball] : balls) show(ball);
        for (const auto& blast : blasts) show(blast);
    }
}
