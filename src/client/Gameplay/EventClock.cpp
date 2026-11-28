#include "EventClock.h"

#include "../Constants.h"
#include "../IO/Components/TextFit.h"
#include "../IO/Components/UIStyle.h"

#include <algorithm>
#include <cstdio>

namespace jrc
{
    namespace
    {
        // CSS px: gap above the pill and its padding.
        constexpr double GAP = 8, PAD_X = 14, PAD_Y = 5;
    }

    EventClock::EventClock() : label(Text::A18M, Text::LEFT, Text::WHITE) {}

    void EventClock::set(uint32_t seconds)
    {
        remaining_ms = static_cast<int64_t>(seconds) * 1000;
        label.change_text(format(remaining_ms));
    }

    void EventClock::update()
    {
        if (!active()) return;
        remaining_ms = std::max<int64_t>(remaining_ms - Constants::TIMESTEP, 0);
        const auto text = format(remaining_ms);
        if (text != label.get_text()) label.change_text(text);
    }

    Rectangle<int16_t> EventClock::bounds() const
    {
        const auto& usable = Constants::usable_ui();
        const auto width = static_cast<int16_t>(label.width() + 2 * Constants::hud_pixels(PAD_X));
        const auto height = static_cast<int16_t>(label.height() + 2 * Constants::hud_pixels(PAD_Y));
        const auto left = static_cast<int16_t>(usable.get_horizontal().center() - width / 2);
        const auto top = static_cast<int16_t>(usable.t() + Constants::hud_pixels(GAP));
        return {left, static_cast<int16_t>(left + width), top, static_cast<int16_t>(top + height)};
    }

    void EventClock::draw() const
    {
        if (!active()) return;
        const auto pill = bounds();
        UIStyle::draw_rounded(pill, static_cast<int16_t>(pill.height() / 2), UIStyle::HUD_STRONG);
        draw_text_in(label, pill, Text::CENTER, Color::WHITE, true);
    }

    std::string EventClock::format(int64_t remaining_ms)
    {
        const long long seconds = (std::max<int64_t>(remaining_ms, 0) + 999) / 1000;
        char text[32];
        if (seconds >= 3600)
            std::snprintf(text, sizeof(text), "%lld:%02lld:%02lld", seconds / 3600, seconds / 60 % 60, seconds % 60);
        else
            std::snprintf(text, sizeof(text), "%02lld:%02lld", seconds / 60, seconds % 60);
        return text;
    }
}
