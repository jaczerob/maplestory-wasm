#include "UIAutoBattleButton.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

namespace jrc
{
    UIAutoBattleButton::UIAutoBattleButton(std::function<bool()> active, std::function<bool()> toggle_state,
        std::function<void(const std::string&)> toast)
        : UIElement({}, {}), active_state(std::move(active)), toggle(std::move(toggle_state)), notify(std::move(toast)),
          on_label(Text::A11B, Text::LEFT, Text::WHITE, "On"), off_label(Text::A11B, Text::LEFT, Text::WHITE, "Off")
    {
        update_layout();
    }

    void UIAutoBattleButton::draw(float) const
    {
        if (button.empty()) return;
        const bool on = active_state();
        UIStyle::draw_circle(button, hovered ? UIStyle::shade(UIStyle::HUD_FILL, 0.06f) : UIStyle::HUD_FILL);
        if (on) UIStyle::draw_ring(button, Constants::ui_pixels(2), UIStyle::ORANGE);
        UIIcons::draw_glyph(UIIcons::Glyph::LOOP, button, Color::WHITE, true);
        if (pill.empty()) return;
        UIStyle::draw_rounded(pill, pill.height() / 2, UIStyle::HUD_FILL);
        draw_text_in(on ? on_label : off_label, pill, Text::CENTER, on ? UIStyle::ORANGE : Color(Color::WHITE));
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
        return button.contains(cursorpos) || pill.contains(cursorpos);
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
        pill = layout.autobattle_pill;
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
    }
}
