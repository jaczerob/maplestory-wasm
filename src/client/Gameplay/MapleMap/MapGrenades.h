#pragma once
#include "../../Graphics/Animation.h"

#include <list>
#include <unordered_map>

namespace jrc
{
    // Server-simulated grenades: the skill's `ball` at each checkpoint, then its `hit` animation on detonation.
    class MapGrenades
    {
    public:
        struct State
        {
            int32_t oid = 0, skill = 0;
            Point<int16_t> position;
            bool left = false;
        };

        // Adds the grenade or moves it to the checkpoint.
        void checkpoint(const State& state);
        // Removes the grenade and plays its explosion where it landed.
        void detonate(const State& state);
        void remove(int32_t oid) { balls.erase(oid); }
        void clear();
        void update();
        void draw(double viewx, double viewy, float alpha) const;

        bool contains(int32_t oid) const { return balls.count(oid) > 0; }
        size_t explosions() const { return blasts.size(); }

    private:
        struct Shown
        {
            Animation animation;
            State state;
        };

        std::unordered_map<int32_t, Shown> balls;
        std::list<Shown> blasts;
    };
}
