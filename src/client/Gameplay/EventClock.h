#pragma once

#include "../Graphics/Text.h"
#include "../Template/Rectangle.h"

#include <cstdint>
#include <string>

namespace jrc
{
    // The owner's event countdown (v83 CLOCK) at the top centre of the HUD.
    class EventClock
    {
    public:
        EventClock();

        // Counts down from seconds; zero clears the clock.
        void set(uint32_t seconds);
        void update();
        void draw() const;

        bool active() const { return remaining_ms > 0; }
        const std::string& text() const { return label.get_text(); }
        // The pill at the top centre of the usable screen.
        Rectangle<int16_t> bounds() const;

        // Milliseconds rounded up to whole seconds as "MM:SS", or "H:MM:SS" from an hour.
        static std::string format(int64_t remaining_ms);

    private:
        int64_t remaining_ms = 0;
        Text label;
    };
}
