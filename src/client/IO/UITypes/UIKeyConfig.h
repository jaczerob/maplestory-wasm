//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
//////////////////////////////////////////////////////////////////////////////
#pragma once

#include "../Keyboard.h"
#include "../KeyConfig.h"
#include "../Components/PanelShell.h"
#include "UIGameOptions.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Character/SkillBook.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>

namespace jrc
{
    // Options > Keys: keyboard, action palette, and skill/item drops, staged until saved.
    class UIKeyConfig : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::KEYCONFIG;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIKeyConfig(const Inventory& inventory, const Skillbook& skillbook);

        void send_icon(const Icon& icon, Point<int16_t> cursorpos) override;

        void stage_mapping(Point<int16_t> cursorposition, Keyboard::Mapping mapping);
        void unstage_mapping(Keyboard::Mapping mapping);
        // Binds a skill or item to a quickslot key and saves it; an empty mapping clears the key.
        static void assign_quickslot_mapping(uint8_t key, Keyboard::Mapping mapping);

    protected:
        enum Buttons : uint16_t
        {
            CANCEL,
            DEFAULT,
            DELETE,
            KEYSETTING,
            OK,
            BUTTON_COUNT
        };

        // Asks to save unsaved changes before closing.
        void close() override;
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        // Another Options section closes this panel (asking to save) and opens Options there.
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool clicked, Point<int16_t> cursorpos) override;

        void reset_to_defaults();
        void clear_bindings();
        // Runs the answer to the save prompt shown by close().
        void finish_close(bool save);
        bool has_unsaved_changes() const { return dirty; }
        Keyboard::Mapping staged_mapping(int32_t key) const;
        // Screen rectangles of the scaled keyboard art and of one key cap.
        Rectangle<int16_t> art_rect() const;
        Rectangle<int16_t> key_rect(KeyConfig::Key key) const;
        // Screen rectangle of an unbound palette action; empty when bound or absent.
        Rectangle<int16_t> palette_rect(int32_t action) const;

    private:
        class KeyIcon : public Icon::Type
        {
        public:
            explicit KeyIcon(Keyboard::Mapping in_mapping) : mapping(in_mapping) {}

            void drop_on_stage() const override;
            void drop_on_equips(Equipslot::Id) const override {}
            void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}
            void drop_on_bindings(Point<int16_t> cursorposition, bool remove) const override;
            Keyboard::Mapping get_key_mapping() const override { return mapping; }

        private:
            Keyboard::Mapping mapping;
        };

        void load_key_bounds();
        void load_action_icons();
        void load_unbound_action_positions();

        void rebuild_dynamic_icons();
        void rebuild_bound_actions();
        void apply_staged_mappings();
        void reset_from_keyboard();
        void sync_quickslot_mapping(const std::set<uint8_t>& keys, Keyboard::Mapping mapping);
        // Closes the panel, then opens the Options section chosen in the navigation, if any.
        void leave();

        Icon* icon_for_mapping(const Keyboard::Mapping& mapping) const;
        Point<int16_t> key_icon_position(KeyConfig::Key key) const;
        Point<int16_t> scaled(Point<int16_t> point) const;
        Point<int16_t> authored_position(Point<int16_t> cursorpos) const;
        KeyConfig::Key key_by_position(Point<int16_t> cursorpos) const;
        int32_t unbound_action_by_position(Point<int16_t> cursorpos) const;

        bool is_action_mapping(const Keyboard::Mapping& mapping) const;
        static KeyType::Id action_type(int32_t action);

        const Inventory& inventory;
        const Skillbook& skillbook;
        Keyboard* keyboard;

        std::map<int32_t, Keyboard::Mapping> staged_mappings;

        nl::node icon;
        std::map<KeyConfig::Key, Rectangle<int16_t>> key_bounds;

        std::map<int32_t, std::unique_ptr<Icon>> action_icons;
        std::map<int32_t, Point<int16_t>> unbound_action_pos;
        std::map<int32_t, std::unique_ptr<Icon>> skill_icons;
        std::map<int32_t, std::unique_ptr<Icon>> item_icons;
        std::set<int32_t> bound_actions;

        bool dirty;
        std::optional<OptionsSection> leave_to;

        std::array<Texture, 3> keyboard_art;
        Point<int16_t> native_size;
        Point<int16_t> origin;
        float scale = 1.0f;
    };
}
