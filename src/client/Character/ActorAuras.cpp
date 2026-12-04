#include "ActorAuras.h"

#include "../Constants.h"

#include <cmath>

namespace jrc
{
    namespace
    {
        // Orbs circle the body's middle like the v83 Combo Attack orbs.
        constexpr int16_t ORB_CENTER = -30, ORB_RADIUS = 32;
        constexpr float ORB_TURN = 0.02f, TAU = 6.2831853f;
    }

    void ActorAuras::set(int32_t key, const Animation& animation, Point<int16_t> offset, int32_t remaining_ms)
    {
        if (remaining_ms == 0) return clear(key);
        auras.insert_or_assign(key, Aura{animation, offset, remaining_ms});
    }

    void ActorAuras::clear(int32_t key)
    {
        auras.erase(key);
    }

    void ActorAuras::clear_ailments()
    {
        auras.erase(auras.upper_bound(0), auras.end());
    }

    void ActorAuras::set_orbs(std::vector<Texture> orbs, int32_t remaining_ms)
    {
        orb_textures = remaining_ms ? std::move(orbs) : std::vector<Texture>{};
        orb_remaining = remaining_ms;
    }

    void ActorAuras::clear()
    {
        auras.clear();
        orb_textures.clear();
    }

    bool ActorAuras::expire(int32_t& remaining)
    {
        if (remaining < 0) return false;
        remaining -= Constants::TIMESTEP;
        return remaining <= 0;
    }

    void ActorAuras::update()
    {
        for (auto it = auras.begin(); it != auras.end();)
        {
            it->second.animation.update();
            it = expire(it->second.remaining) ? auras.erase(it) : std::next(it);
        }
        if (!orb_textures.empty() && expire(orb_remaining)) orb_textures.clear();
        orb_angle = std::fmod(orb_angle + ORB_TURN, TAU);
    }

    void ActorAuras::draw(Point<int16_t> feet, float alpha) const
    {
        for (const auto& [key, aura] : auras)
            aura.animation.draw(DrawArgument(feet + aura.offset), alpha);
        const auto count = orb_textures.size();
        for (size_t i = 0; i < count; ++i)
        {
            const float angle = orb_angle + TAU * static_cast<float>(i) / static_cast<float>(count);
            const Point<int16_t> at(static_cast<int16_t>(std::lround(ORB_RADIUS * std::cos(angle))),
                static_cast<int16_t>(ORB_CENTER + std::lround(ORB_RADIUS * std::sin(angle) / 2)));
            orb_textures[i].draw(DrawArgument(feet + at));
        }
    }
}
