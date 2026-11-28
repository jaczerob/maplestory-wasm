#include "ScriptGuide.h"

#include "../Constants.h"
#include "../IO/Components/UIStyle.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        // Above the head, where Char draws its chat balloon.
        constexpr int16_t HEAD = 85;
        // The badge floats beside the head.
        constexpr int16_t BADGE_X = -44, BADGE_Y = -64, BADGE_HEIGHT = 16, BADGE_PADDING = 6;
    }

    ScriptGuide::ScriptGuide() : label(Text::A11M, Text::CENTER, Text::WHITE, "Guide") {}

    void ScriptGuide::spawn(bool value)
    {
        visible = value;
    }

    void ScriptGuide::talk(const std::string& text)
    {
        balloon.change_text(text, TALK_WIDTH);
        hint_left = 0;
    }

    void ScriptGuide::hint(uint32_t id)
    {
        art = nl::nx::ui["tutorial.img"][std::to_string(id)];
        shown_hint = id;
        hint_left = HINT_DURATION;
        balloon.expire();
    }

    void ScriptGuide::clear()
    {
        visible = false;
        balloon.expire();
        hint_left = 0;
    }

    void ScriptGuide::update()
    {
        balloon.update();
        if (hint_left <= 0) return;
        art.update();
        hint_left = std::max<int16_t>(hint_left - Constants::TIMESTEP, 0);
    }

    Rectangle<int16_t> ScriptGuide::badge(Point<int16_t> player) const
    {
        const int16_t half = label.width() / 2 + BADGE_PADDING, x = player.x() + BADGE_X, y = player.y() + BADGE_Y;
        return {static_cast<int16_t>(x - half), static_cast<int16_t>(x + half), static_cast<int16_t>(y - BADGE_HEIGHT / 2),
                static_cast<int16_t>(y + BADGE_HEIGHT / 2)};
    }

    void ScriptGuide::draw(Point<int16_t> player, float alpha) const
    {
        Point<int16_t> anchor = player - Point<int16_t>(0, HEAD);
        if (visible) {
            const auto bounds = badge(player);
            UIStyle::draw_rounded(bounds, BADGE_HEIGHT / 2, UIStyle::STEEL);
            label.draw(Point<int16_t>(bounds.get_horizontal().center(), bounds.t() + 1));
            anchor = {bounds.get_horizontal().center(), bounds.t()};
        }
        if (hint_left > 0) art.draw(anchor, alpha);
        balloon.draw(anchor);
    }
}
