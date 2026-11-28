#pragma once
#include "../Graphics/Animation.h"
#include "../Graphics/Text.h"
#include "../IO/Components/ChatBalloon.h"

#include <cstdint>
#include <string>

namespace jrc
{
    // The Lua tutorial guide (v83 SPAWN_GUIDE and TALK_GUIDE) beside the player: a badge while spawned and
    // one message, a talk line or a UI tutorial.img hint, shown even when no guide is spawned.
    class ScriptGuide
    {
    public:
        // v83 TALK_GUIDE timing: talk is 200 px wide for ChatBalloon::DURATION (4 s), a hint stays 7 s.
        static constexpr uint16_t TALK_WIDTH = 200;
        static constexpr int16_t HINT_DURATION = 7000;

        ScriptGuide();

        void spawn(bool visible);
        // A new talk line or hint replaces the current message.
        void talk(const std::string& text);
        void hint(uint32_t id);
        void clear();

        void update();
        // player is the owner's absolute (screen) position.
        void draw(Point<int16_t> player, float alpha) const;

        bool spawned() const { return visible; }
        bool talking() const { return balloon.active(); }
        bool hinting() const { return hint_left > 0; }
        uint32_t hint_id() const { return shown_hint; }

    private:
        Rectangle<int16_t> badge(Point<int16_t> player) const;

        bool visible = false;
        ChatBalloon balloon;
        Animation art;
        uint32_t shown_hint = 0;
        int16_t hint_left = 0;
        Text label;
    };
}
