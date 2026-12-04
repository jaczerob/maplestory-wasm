#pragma once
#include "../IO/KeyAction.h"

#include <cstdint>

namespace jrc
{
    // The owner's mob skill ailments as they change v83 input, movement and stats (D13). Curse only
    // halves EXP on the server; Poison only drains HP there.
    class OwnerAilments
    {
    public:
        // Darkness keeps this share of accuracy, as the server's hit check does.
        static constexpr int32_t DARKNESS_ACCURACY_PERCENT = 80;

        struct State
        {
            bool stun = false, confuse = false, weaken = false, darkness = false, seal = false;
            // Seduce walks the owner: -1 left, 1 right, 0 not seduced.
            int8_t seduce = 0;
            // Slow's percentage cut to SPEED; zero is none.
            int32_t slow = 0;
        };

        void set(const State& next) { state = next; }
        const State& get() const { return state; }

        // The key an input acts as: Confuse swaps left and right.
        KeyAction::Id remap(KeyAction::Id action) const
        {
            if (!state.confuse) return action;
            return action == KeyAction::LEFT ? KeyAction::RIGHT : action == KeyAction::RIGHT ? KeyAction::LEFT : action;
        }

        // Stun stops every move, Seduce takes the steering and jumps, Weaken stops jumping.
        bool allows(KeyAction::Id action) const
        {
            const bool move = action == KeyAction::LEFT || action == KeyAction::RIGHT || action == KeyAction::UP ||
                action == KeyAction::DOWN;
            const bool jump = action == KeyAction::JUMP;
            if (state.stun) return !move && !jump;
            if (state.seduce) return !move && !jump;
            return !(jump && state.weaken);
        }

        // The horizontal key Seduce holds down, or NOACTION.
        KeyAction::Id forced_walk() const
        {
            return state.seduce < 0 ? KeyAction::LEFT : state.seduce > 0 ? KeyAction::RIGHT : KeyAction::NOACTION;
        }

        bool can_attack() const { return !state.stun; }
        bool can_use_skill() const { return !state.stun && !state.seal; }

        int32_t speed(int32_t speed) const { return speed * (100 - clamp_percent(state.slow)) / 100; }
        int32_t accuracy(int32_t accuracy) const
        {
            return state.darkness ? accuracy * DARKNESS_ACCURACY_PERCENT / 100 : accuracy;
        }

    private:
        static int32_t clamp_percent(int32_t x) { return x < 0 ? 0 : x > 100 ? 100 : x; }

        State state;
    };
}
