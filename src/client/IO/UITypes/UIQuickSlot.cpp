#include "UIQuickSlot.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Net/Packets/ExtendedQuickslotPackets.h"

#include <algorithm>
#include <string>

namespace jrc
{
    namespace
    {
        constexpr int COLUMNS = 6;

        uint8_t label_key(uint8_t key)
        {
            switch (key)
            {
            case 85: return 29;
            case 86: return 42;
            case 87: return 56;
            default: return key;
            }
        }
    }

    UIQuickSlot::UIQuickSlot(Keyboard& in_keyboard)
        : UIPanel("Quick Slots"), keyboard(in_keyboard), staged_keys(keyboard.get_quickslots()),
          hint(Text::A12M, Text::LEFT, Text::SLATE, "Select a slot, then press a key.")
    {
        dirty = keyboard.get_quickslots_needs_save();
        for (size_t i = staged_keys.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
            staged_keys.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);

        buttons[DEFAULT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Default", PanelButton::SECONDARY);
        buttons[CANCEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Cancel", PanelButton::SECONDARY);
        buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");

        for (int key = 1; key < 256; ++key)
        {
            if (!Keyboard::is_bindable_key(static_cast<uint8_t>(key)))
                continue;

            const std::string name = Keyboard::display_name(static_cast<uint8_t>(key));
            if (!name.empty())
                key_labels.emplace(static_cast<uint8_t>(key), Text(Text::A11M, Text::CENTER, Text::SLATE, name));
        }
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIQuickSlot::layout_content()
    {
        const auto area = content();
        const int16_t gap = Constants::ui_pixels(8);
        const int16_t target = Constants::ui_pixels(44);
        const int16_t action = Constants::ui_pixels(96);
        const auto grid_top = static_cast<int16_t>(area.t() + hint.height() + gap);
        const int rows = static_cast<int>(SLOTS) / COLUMNS;
        const int by_width = (area.width() - (COLUMNS - 1) * gap) / COLUMNS;
        const int by_height = (area.b() - target - gap - grid_top - (rows - 1) * gap) / rows;
        const auto cell = static_cast<int16_t>(std::max(0, std::min({by_width, by_height, +Constants::ui_pixels(56)})));
        const auto left = static_cast<int16_t>(area.l() + (area.width() - COLUMNS * cell - (COLUMNS - 1) * gap) / 2);
        for (int slot = 0; slot < static_cast<int>(SLOTS); ++slot)
        {
            const auto x = static_cast<int16_t>(left + slot % COLUMNS * (cell + gap));
            const auto y = static_cast<int16_t>(grid_top + slot / COLUMNS * (cell + gap));
            slots[slot] = {x, static_cast<int16_t>(x + cell), y, static_cast<int16_t>(y + cell)};
        }

        // Default on the left; Cancel and OK on the right.
        const auto bottom = static_cast<int16_t>(area.b() - position.y());
        const auto top = static_cast<int16_t>(bottom - target);
        const auto l = static_cast<int16_t>(area.l() - position.x());
        const auto r = static_cast<int16_t>(area.r() - position.x());
        static_cast<PanelButton&>(*buttons.at(DEFAULT)).set_area({l, static_cast<int16_t>(l + action), top, bottom});
        static_cast<PanelButton&>(*buttons.at(CANCEL)).set_area({static_cast<int16_t>(r - 2 * action - gap),
            static_cast<int16_t>(r - action - gap), top, bottom});
        static_cast<PanelButton&>(*buttons.at(OK)).set_area({static_cast<int16_t>(r - action), r, top, bottom});
    }

    Rectangle<int16_t> UIQuickSlot::slot_bounds(size_t slot) const
    {
        return slots[slot];
    }

    void UIQuickSlot::draw_content(float) const
    {
        const auto area = content();
        hint.draw(area.getlt());
        for (size_t slot = 0; slot < SLOTS; ++slot)
        {
            const auto& cell = slots[slot];
            const bool selected = static_cast<int>(slot) == selected_slot;
            UIStyle::draw_rounded(cell, UIStyle::SLOT_RADIUS, UIStyle::SLOT);
            if (selected) UIStyle::draw_outline(cell, UIStyle::SLOT_RADIUS, 2, UIStyle::ORANGE);
            if (auto label = key_labels.find(staged_keys[slot]); label != key_labels.end())
                draw_text_in(label->second, cell, Text::CENTER);
        }
    }

    bool UIQuickSlot::assign_key(int32_t glfw_key)
    {
        if (selected_slot < 0)
            return false;

        std::optional<uint8_t> key = keyboard.get_maple_key(glfw_key);
        if (!key)
            return false;

        *key = label_key(*key);

        const uint8_t previous = staged_keys[selected_slot];
        for (size_t slot = 0; slot < SLOTS; ++slot)
        {
            if (slot != static_cast<size_t>(selected_slot) && staged_keys[slot] == *key)
                staged_keys[slot] = previous;
        }

        staged_keys[selected_slot] = *key;
        selected_slot = -1;
        dirty = keyboard.get_quickslots_needs_save() || staged_keys != keyboard.get_quickslots();
        return true;
    }

    bool UIQuickSlot::is_capturing() const
    {
        return selected_slot >= 0;
    }

    Button::State UIQuickSlot::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case DEFAULT:
            for (size_t slot = 0; slot < SLOTS; ++slot)
                staged_keys[slot] = Keyboard::DEFAULT_QUICKSLOTS[slot];
            selected_slot = -1;
            dirty = keyboard.get_quickslots_needs_save() || staged_keys != keyboard.get_quickslots();
            break;
        case CANCEL:
            close();
            break;
        case OK:
            apply();
            deactivate();
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIQuickSlot::close()
    {
        reset();
        UIPanel::close();
    }

    UIElement::CursorResult UIQuickSlot::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (CursorResult result = UIPanel::send_window_cursor(clicked, cursorpos))
            return result;

        int slot = slot_by_position(cursorpos);
        if (slot < 0)
            return {};

        if (clicked)
        {
            selected_slot = slot;
            return {Cursor::CLICKING, true};
        }
        return {Cursor::CANCLICK, true};
    }

    int UIQuickSlot::slot_by_position(Point<int16_t> cursorpos) const
    {
        for (size_t slot = 0; slot < SLOTS; ++slot)
            if (slots[slot].contains(cursorpos))
                return static_cast<int>(slot);
        return -1;
    }

    void UIQuickSlot::reset()
    {
        staged_keys = keyboard.get_quickslots();
        for (size_t i = staged_keys.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
            staged_keys.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);
        selected_slot = -1;
        dirty = false;
    }

    void UIQuickSlot::apply()
    {
        if (dirty)
        {
            SaveExtendedQuickslotsPacket(staged_keys).dispatch();
            keyboard.set_quickslots(staged_keys);
        }
        reset();
    }
}
