#pragma once
#include "../UIElement.h"

#include "../../Graphics/Text.h"

#include <functional>
#include <string>

namespace jrc
{
    // HUD auto-battle button: a HUD_FILL circle with a loop glyph, ORANGE ring while on, and an On/Off pill.
    class UIAutoBattleButton : public UIElement
    {
    public:
        static constexpr Type TYPE = AUTOBATTLE;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;
        // Shown when a toggle cannot turn auto-battle on; /ab reports the same text.
        static constexpr const char* REJECTED = "Auto-battle disabled (requires a living character on a ground map).";

        // active reports the current state (manual input may stop it); toggle switches it and returns the new
        // state; notify shows a toast.
        UIAutoBattleButton(std::function<bool()> active, std::function<bool()> toggle,
            std::function<void(const std::string&)> notify);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_cursor(bool clicked, Point<int16_t> cursorpos) override;
        UIElement::Type get_type() const override;

    private:
        void update_layout();

        std::function<bool()> active_state;
        std::function<bool()> toggle;
        std::function<void(const std::string&)> notify;
        Rectangle<int16_t> button;
        Rectangle<int16_t> pill;
        Text on_label;
        Text off_label;
        bool hovered = false;
        uint64_t last_press = 0;
    };
}
