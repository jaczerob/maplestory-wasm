#include "ComboCounter.h"

#include "../Constants.h"
#include "../IO/Components/TextFit.h"
#include "../IO/Components/UIStyle.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        // CSS px: gap above the pill and its padding.
        constexpr double GAP = 8, PAD_X = 14, PAD_Y = 5;
    }

    ComboCounter::ComboCounter() : label(Text::A18M, Text::LEFT, Text::WHITE) {}

    void ComboCounter::set(int32_t count)
    {
        remaining_ms = count > 0 ? SHOW_MS : 0;
        label.change_text(count > 0 ? std::to_string(count) + " Combo" : "");
    }

    void ComboCounter::update()
    {
        remaining_ms = std::max(remaining_ms - Constants::TIMESTEP, 0);
    }

    Rectangle<int16_t> ComboCounter::bounds(int16_t top) const
    {
        const auto& usable = Constants::usable_ui();
        const auto width = static_cast<int16_t>(label.width() + 2 * Constants::hud_pixels(PAD_X));
        const auto height = static_cast<int16_t>(label.height() + 2 * Constants::hud_pixels(PAD_Y));
        const auto left = static_cast<int16_t>(usable.get_horizontal().center() - width / 2);
        const auto y = static_cast<int16_t>(top + Constants::hud_pixels(GAP));
        return {left, static_cast<int16_t>(left + width), y, static_cast<int16_t>(y + height)};
    }

    void ComboCounter::draw(int16_t top) const
    {
        if (!active()) return;
        const auto pill = bounds(top);
        UIStyle::draw_rounded(pill, static_cast<int16_t>(pill.height() / 2), UIStyle::HUD_STRONG);
        draw_text_in(label, pill, Text::CENTER, Color::WHITE, true);
    }
}
