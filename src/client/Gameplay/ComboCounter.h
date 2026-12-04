#pragma once

#include "../Graphics/Text.h"
#include "../Template/Rectangle.h"

#include <cstdint>
#include <string>

namespace jrc
{
    // The owner's Aran combo count (v83 ARAN_COMBO_COUNTER), a pill under the event clock. It hides once the
    // server's 3-second combo window passes without a new count.
    class ComboCounter
    {
    public:
        static constexpr int32_t SHOW_MS = 3'000;

        ComboCounter();

        // Shows count for SHOW_MS; zero or less hides it.
        void set(int32_t count);
        void update();
        // Draws the pill with its top edge at top.
        void draw(int16_t top) const;

        bool active() const { return remaining_ms > 0; }
        const std::string& text() const { return label.get_text(); }
        Rectangle<int16_t> bounds(int16_t top) const;

    private:
        int32_t remaining_ms = 0;
        Text label;
    };
}
