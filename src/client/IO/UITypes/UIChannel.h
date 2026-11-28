#pragma once
#include "../Components/PanelShell.h"

#include <optional>
#include <string>

namespace jrc
{
    // Channel panel: one button per channel with the current one disabled, and a status line below. A press
    // sends the change and disables every button until the Handoff replaces the field or the server refuses.
    class UIChannel : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::CHANNEL;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // count: channels in the sign-in list; current: the field's 0-based channel.
        UIChannel(size_t count, uint8_t current);

        // The change was refused: the buttons re-enable and the reason replaces the status line.
        void rejected(const std::string& reason);

    protected:
        Button::State button_pressed(uint16_t id) override;
        void layout_content() override;
        void draw_content(float alpha) const override;

        std::optional<uint8_t> pending() const { return target; }
        const std::string& status() const { return message; }

    private:
        void refresh();

        size_t count;
        uint8_t current;
        std::optional<uint8_t> target;
        bool refused = false;
        std::string message;
        Text note;
        Rectangle<int16_t> note_area;
    };
}
