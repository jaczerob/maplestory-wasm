#pragma once
#include "../Graphics/Animation.h"
#include "../Graphics/Texture.h"

#include <map>
#include <vector>

namespace jrc
{
    // Looping effects held on one character: ailments, combo orbs, energy charge and a held charge.
    class ActorAuras
    {
    public:
        // Ailment auras use their positive AilmentKind as the key.
        enum Key : int32_t { ENERGY = -1, CHARGE = -2 };
        // remaining_ms below zero shows the aura until cleared.
        static constexpr int32_t UNTIL_CLEARED = -1;

        // Shows animation at offset from the character's feet; replaces the aura under key.
        void set(int32_t key, const Animation& animation, Point<int16_t> offset, int32_t remaining_ms);
        void clear(int32_t key);
        // Clears every ailment aura.
        void clear_ailments();
        // Orbs circling the character's body, one texture each; none clears them.
        void set_orbs(std::vector<Texture> orbs, int32_t remaining_ms);
        void clear();

        bool has(int32_t key) const { return auras.count(key) > 0; }
        size_t orbs() const { return orb_textures.size(); }

        // Advances animations and timers by one step; expired auras end.
        void update();
        void draw(Point<int16_t> feet, float alpha) const;

    private:
        struct Aura
        {
            Animation animation;
            Point<int16_t> offset;
            int32_t remaining;
        };

        static bool expire(int32_t& remaining);

        std::map<int32_t, Aura> auras;
        std::vector<Texture> orb_textures;
        int32_t orb_remaining = 0;
        float orb_angle = 0.0f;
    };
}
