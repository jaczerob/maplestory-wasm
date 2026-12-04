//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
//////////////////////////////////////////////////////////////////////////////
#pragma once

#include "../Keyboard.h"
#include "../KeyConfig.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "UIGameOptions.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Character/SkillBook.h"

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace jrc
{
    // Options key groups: two columns of action rows with key buttons. Select a key button, then press a key.
    // Edits are staged until saved.
    class UIKeyConfig : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::KEYCONFIG;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIKeyConfig(const Inventory& inventory, const Skillbook& skillbook);

        void update() override;
        void send_icon(const Icon& icon, Point<int16_t> cursorpos) override;
        void send_scroll(double yoffset) override;
        // Escape cancels a key selection before it closes the panel.
        void send_key(int32_t keycode, bool pressed, bool escape) override;

        // Gives the selected row a GLFW key; false when no row is selected or the key cannot be bound.
        bool assign_key(int32_t glfw_key);
        bool is_capturing() const { return selected >= 0; }
        // Shows a key group (KEYS to CHAT).
        void show_section(OptionsSection section) { select_tab(static_cast<size_t>(section)); }

        // Stages a dropped mapping on the quick slot row under the cursor; a pet potion row takes a USE item that
        // restores its stat.
        void stage_mapping(Point<int16_t> cursorposition, Keyboard::Mapping mapping);
        void unstage_mapping(Keyboard::Mapping mapping);
        // Binds a skill or item to a quickslot key and saves it; an empty mapping clears the key.
        static void assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping);

    protected:
        enum Buttons : uint16_t { RESET, DELETE_ALL, SAVE, BUTTON_COUNT };

        // Asks to save unsaved changes before closing.
        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        // A key group switches the rows; Game or Sound closes this panel (asking to save) and opens Options there.
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool clicked, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool clicked, Point<int16_t> cursorpos) override;

        void reset_to_defaults();
        void clear_bindings();
        // Runs the answer to the save prompt shown by close().
        void finish_close(bool save);
        bool has_unsaved_changes() const;
        Keyboard::Mapping staged_mapping(int32_t key) const;
        const Keyboard::Quickslots& staged_quickslots() const { return staged_slots; }

        // Rows of the shown group; screen rectangles are empty when scrolled out.
        size_t row_count() const;
        const std::string& row_label(size_t row) const;
        // The row's key name, empty when unbound.
        std::string key_label(size_t row) const;
        bool fixed(size_t row) const;
        int selected_row() const { return selected; }
        Rectangle<int16_t> row_bounds(size_t row) const;
        Rectangle<int16_t> key_bounds(size_t row) const;

    private:
        using Updates = std::vector<std::tuple<int32_t, uint8_t, int32_t>>;

        // An action row, or a fixed key (no mapping) shown by name or glyph.
        struct Control
        {
            std::string label;
            Keyboard::Mapping mapping;
            std::string fixed_key;
            std::optional<UIIcons::Glyph> glyph;
        };

        // The action rows of a key group; quick slot rows come from the staged quickslots.
        static const std::vector<Control>& controls(OptionsSection section);

        void build_rows();
        void update_keys();
        // Stages mapping on key and its left/right twin; the mapping leaves its other keys.
        void stage_key(uint8_t key, Keyboard::Mapping mapping);
        // Keymap packet entries that would make the keyboard match the staged mappings.
        Updates pending_updates() const;
        void apply_staged_mappings();
        void reset_from_keyboard();
        void sync_quickslot_mapping(const std::set<uint8_t>& keys, Keyboard::Mapping mapping);
        void select(int row);
        // Closes the panel, then opens the Options section chosen in the navigation, if any.
        void leave();
        int row_at(Point<int16_t> cursorpos) const;
        bool quickslot_rows() const;
        // The pet potion (0 HP, 1 MP) a Quick Slots row sets, or -1.
        int pet_row(size_t row) const;

        Keyboard* keyboard;
        std::map<int32_t, Keyboard::Mapping> staged_mappings;
        Keyboard::Quickslots staged_slots;
        std::array<int32_t, 2> staged_potions{};
        std::vector<Control> rows;
        std::vector<Text> labels;
        std::vector<Text> keys;
        PanelScroll scroll;
        Rectangle<int16_t> grid;
        Text hint;
        int16_t row_height = 0;
        int16_t gap = 0;
        size_t visible_lines = 0;
        size_t shown = static_cast<size_t>(OptionsSection::KEYS);
        int selected = -1;
        int hovered = -1;
        uint64_t row_press = 0;
        bool dirty = false;
        std::optional<OptionsSection> leave_to;
    };
}
