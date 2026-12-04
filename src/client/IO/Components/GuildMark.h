#pragma once
#include "../../Graphics/Texture.h"
#include "../../Template/Rectangle.h"

#include "social_guild.pb.h"

namespace jrc
{
    // A guild emblem from UI/GuildMark.img: the background, then the mark over it, each in its color.
    class GuildMark
    {
    public:
        // Backgrounds are 17 px square; marks are smaller and placed by their origin.
        static constexpr int16_t SIZE = 17;

        GuildMark() = default;
        explicit GuildMark(const kitty_game_v1_GuildEmblem& emblem);

        // True when neither part has art, such as an unknown or empty emblem.
        bool empty() const;
        // Scales the art to fill bounds' smaller side, from its top left.
        void draw(const Rectangle<int16_t>& bounds) const;

    private:
        Texture background, mark;
    };
}
