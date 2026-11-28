#include "MiniRoomBalloon.h"

#include "UIIcons.h"
#include "UIStyle.h"

#include <algorithm>

namespace jrc
{
    MiniRoomBalloon::MiniRoomBalloon(const std::string& title, const std::string& detail, bool locked)
        : title(Text::A11M, Text::LEFT, Text::WHITE, title), detail(Text::A11M, Text::CENTER, Text::LIGHTGREY, detail),
          locked(locked) {}

    Rectangle<int16_t> MiniRoomBalloon::bounds(Point<int16_t> anchor) const
    {
        const int16_t heading = title.width() + (locked ? LOCK + LOCK_GAP : 0);
        const int16_t width = std::max(heading, detail.width()) + 2 * PADDING;
        const int16_t height = title.height() + LINE_GAP + detail.height() + 2 * PADDING;
        const int16_t left = anchor.x() - width / 2;
        return {left, static_cast<int16_t>(left + width), static_cast<int16_t>(anchor.y() - height), anchor.y()};
    }

    void MiniRoomBalloon::draw(Point<int16_t> anchor) const
    {
        const auto area = bounds(anchor);
        UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG);
        const int16_t center = area.get_horizontal().center(), top = area.t() + PADDING;
        int16_t left = center - (title.width() + (locked ? LOCK + LOCK_GAP : 0)) / 2;
        if (locked) {
            const int16_t middle = top + title.height() / 2;
            UIIcons::draw_glyph_in(UIIcons::Glyph::LOCK, {left, static_cast<int16_t>(left + LOCK),
                static_cast<int16_t>(middle - LOCK / 2), static_cast<int16_t>(middle + LOCK / 2)}, UIStyle::SELECTED);
            left += LOCK + LOCK_GAP;
        }
        title.draw(Point<int16_t>(left, top));
        detail.draw(Point<int16_t>(center, top + title.height() + LINE_GAP));
    }
}
