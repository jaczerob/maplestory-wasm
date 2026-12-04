#pragma once
#include "../../Graphics/Animation.h"

#include "nlnx/node.hpp"

#include <string>
#include <unordered_map>

namespace jrc
{
    // Every field actor's summons, drawn from their skill's Skill.wz `summon` animations.
    class MapSummons
    {
    public:
        enum Action { NONE, SPAWN, ATTACK, HIT, REMOVE };
        struct State
        {
            int32_t oid = 0, owner = 0, skill = 0;
            Point<int16_t> position;
            bool left = false, moving = false, flying = false;
            // A bullet in flight draws the skill's `attack1/info/ball` at ball_position (D14).
            bool ball = false;
            Point<int16_t> ball_position;
        };

        // Moves or adds the summon and plays the action's pose once; removal plays `die` first when it has one.
        void change(const State& state, Action action, bool removed, bool animated);
        void clear() { summons.clear(); }
        void update();
        void draw(double viewx, double viewy, float alpha) const;

        bool contains(int32_t oid) const { return summons.count(oid) > 0; }
        size_t size() const { return summons.size(); }
        // The pose the summon shows, or empty without one.
        std::string pose(int32_t oid) const;
        bool has_ball(int32_t oid) const;

    private:
        struct Summon
        {
            State state;
            nl::node art;
            std::string pose;
            Animation animation, ball;
            bool once = false, dying = false;
        };

        // Plays the named pose once or looping; false when the skill has no such pose.
        static bool play(Summon& summon, const std::string& pose, bool once);
        static void idle(Summon& summon);

        std::unordered_map<int32_t, Summon> summons;
    };
}
