#include "UIAutoBattleButton.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include <algorithm>

namespace jrc
{
    UIAutoBattleButton::UIAutoBattleButton(std::function<bool()> active, std::function<bool()> toggle_state,
        std::function<void(const std::string&)> toast)
        : UIElement({}, {}), active_state(std::move(active)), toggle(std::move(toggle_state)), notify(std::move(toast)),
          auto_label(Text::A13B, Text::LEFT, Text::WHITE, "AUTO"),
          battle_label(Text::A13B, Text::LEFT, Text::WHITE, "BATTLE")
    {
        update_layout();
    }

    void UIAutoBattleButton::draw(float) const
    {
        if (face.empty()) return;
        const bool on = active_state();
        UIStyle::draw_circle(face, hovered ? UIStyle::shade(UIStyle::HUD_FILL, 0.06f) : UIStyle::HUD_FILL);
        if (on) UIStyle::draw_ring(face, Constants::hud_pixels(2), UIStyle::ORANGE);
        // The lettering fills the middle of the circle and scales with it; rows are percent of its size,
        // and both words share one letter height.
        const auto band = [this](int from, int to) {
            const int size = face.width(), inset = size * 14 / 100;
            return Rectangle<int16_t>(static_cast<int16_t>(face.l() + inset), static_cast<int16_t>(face.r() - inset),
                static_cast<int16_t>(face.t() + size * from / 100), static_cast<int16_t>(face.t() + size * to / 100));
        };
        const Color tint = on ? UIStyle::ORANGE : Color(Color::WHITE);
        const auto top = band(27, 49), bottom = band(52, 74);
        const float scale = std::min(text_fit_scale(auto_label, top), text_fit_scale(battle_label, bottom));
        draw_text_scaled_in(auto_label, top, tint, scale);
        draw_text_scaled_in(battle_label, bottom, tint, scale);
    }

    void UIAutoBattleButton::update()
    {
        UIElement::update();
        update_layout();
    }

    void UIAutoBattleButton::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIAutoBattleButton::is_in_range(Point<int16_t> cursorpos) const
    {
        return button.contains(cursorpos);
    }

    UIElement::CursorResult UIAutoBattleButton::send_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        hovered = is_in_range(cursorpos);
        if (!hovered) return {};
        const auto press = UI::get().get_cursor_press_id();
        if (pressed && press != last_press)
        {
            last_press = press;
            const bool was_on = active_state();
            if (!toggle() && !was_on) notify(REJECTED);
        }
        return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIAutoBattleButton::remove_cursor(bool, Point<int16_t>)
    {
        hovered = false;
        return false;
    }

    UIElement::Type UIAutoBattleButton::get_type() const
    {
        return TYPE;
    }

    void UIAutoBattleButton::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        button = layout.autobattle;
        face = layout.autobattle_face;
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
    }
}
