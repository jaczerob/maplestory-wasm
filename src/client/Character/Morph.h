#pragma once
#include "Look/Stance.h"

#include "../Graphics/Animation.h"

#include <map>
#include <string>

namespace jrc
{
    // A transformed look (Morph/<id>.img) drawn in place of the character's own.
    class Morph
    {
    public:
        Morph() = default;
        explicit Morph(int32_t morph_id);

        int32_t get_id() const { return id; }
        // False without art, so the character's own look is drawn.
        explicit operator bool() const { return !actions.empty(); }

        // Plays the character's stance; stances without art play the stand action.
        void set_stance(Stance::Id stance);
        void update();
        void draw(const DrawArgument& args, float alpha) const;

        // Stances with morph actions; the rest play stand.
        static constexpr Stance::Id STANCES[] = {Stance::STAND1, Stance::WALK1, Stance::JUMP, Stance::ALERT,
                                                 Stance::PRONE, Stance::FLY, Stance::LADDER, Stance::ROPE, Stance::SIT};
        // Morph.meta image of a morph ID, such as 0001.img or 1000.img.
        static std::string image(int32_t morph_id);
        // Morph action of a stance: stand1 and walk1 are stand and walk.
        static std::string action(Stance::Id stance);

    private:
        std::map<Stance::Id, Animation> actions;
        Stance::Id stance = Stance::STAND1;
        int32_t id = 0;
    };
}
