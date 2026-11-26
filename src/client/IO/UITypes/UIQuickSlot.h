#pragma once

#include "../Components/PanelShell.h"
#include "../Keyboard.h"
#include "../../Graphics/Text.h"

#include <array>
#include <map>

namespace jrc
{
    // Quick slot key editor: select a slot, press a key, then confirm.
    class UIQuickSlot : public UIPanel
    {
    public:
        static constexpr Type TYPE = QUICKSLOTCONFIG;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;
        static constexpr size_t SLOTS = 12;

        explicit UIQuickSlot(Keyboard& keyboard);

        bool assign_key(int32_t glfw_key);
        bool is_capturing() const;

    protected:
        enum Buttons : uint16_t { DEFAULT, CANCEL, OK };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool clicked, Point<int16_t> cursorpos) override;
        // Screen rectangle of an editor slot.
        Rectangle<int16_t> slot_bounds(size_t slot) const;

    private:
        int slot_by_position(Point<int16_t> cursorpos) const;
        void reset();
        void apply();

        Keyboard& keyboard;
        Keyboard::Quickslots staged_keys;
        std::map<uint8_t, Text> key_labels;
        std::array<Rectangle<int16_t>, SLOTS> slots;
        Text hint;
        int selected_slot = -1;
        bool dirty = false;
    };
}
