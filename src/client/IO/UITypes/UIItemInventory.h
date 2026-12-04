//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#pragma once
#include "UIEquipInventory.h"

#include "../Components/Icon.h"
#include "../Components/ItemCard.h"
#include "../Components/PanelControls.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Graphics/Text.h"

#include <array>
#include <map>

namespace jrc
{
    class CharLook;
    class CharStats;

    // The Bag: an Equipment | Cash | Pet switch over the equipped slots around the character column on the left, the
    // inventory tab glyphs over a five-column slot grid and a footer on the right; worn and bag slots share one
    // size. Selecting a slot opens the item popup. I, E, and the HUD Bag button open it.
    // Spec: docs/mobile-ui/unified-ui.md#revision-3.
    class UIItemInventory : public UIPanel
    {
    public:
        static constexpr Type TYPE = ITEMINVENTORY;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // Without a look or stats the preview or the name and level are left out.
        explicit UIItemInventory(const Inventory& inventory, const CharLook* look = nullptr,
            const CharStats* stats = nullptr);

        void update() override;
        void toggle_active() override;
        void doubleclick(Point<int16_t> position) override;
        void send_icon(const Icon& icon, Point<int16_t> position) override;
        void send_scroll(double yoffset) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

        // Icons are rebuilt on the next update; packet handlers never load assets.
        void modify(InventoryType::Id type, int16_t pos, int8_t mode, int16_t arg);
        void enable_sort();
        void enable_gather();
        // The equipped slots, which take the EQUIPPED inventory changes.
        UIEquipInventory& get_equips() { return equips; }

    protected:
        static constexpr uint16_t TAB_COUNT = 5;
        // Tabs take BT_TAB to BT_TAB + TAB_COUNT - 1; the pet layer's Next and Ignore buttons follow them.
        enum Buttons : uint16_t { BT_GATHER, BT_SORT, BT_CLOSE_ITEM, BT_DROP, BT_ACTION, BT_TAB };
        static constexpr uint16_t BT_PET_NEXT = BT_TAB + TAB_COUNT, BT_PET_IGNORE = BT_PET_NEXT + 1;

        // A selected slot: an inventory tab and slot, or EQUIPPED and the worn address.
        struct Selection
        {
            InventoryType::Id tab = InventoryType::NONE;
            int16_t slot = 0;

            bool operator==(const Selection& other) const { return tab == other.tab && slot == other.slot; }
        };

        void close() override;
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> position) override;
        bool remove_window_cursor(bool down, Point<int16_t> position) override;

        size_t tab_index() const { return tab; }
        InventoryType::Id current_tab() const;
        // Out-of-range tabs are ignored.
        void show_tab(size_t index);
        size_t columns() const { return cols; }
        size_t visible_rows() const { return rows; }
        // Screen rectangle of a slot in view; empty when it is scrolled out.
        Rectangle<int16_t> slot_bounds(int16_t slot) const;
        // Slot number under a screen point, or 0.
        int16_t slot_at(Point<int16_t> position) const;
        size_t first_row() const { return scroll.first(); }
        Rectangle<int16_t> scroll_area() const { return bar; }
        Rectangle<int16_t> left_pane() const { return left; }
        Rectangle<int16_t> right_pane() const { return right; }
        Rectangle<int16_t> footer_area() const { return footer; }
        // Screen square of a tab's glyph, centred with its count caption in the tab; empty out of range.
        Rectangle<int16_t> tab_glyph(size_t index) const;
        // The character's backdrop: the preview column below the level and name.
        Rectangle<int16_t> figure_area() const;
        // Equipment (0), Cash (1) or Pet (2) segment of the switch.
        Rectangle<int16_t> layer_bounds(size_t index) const { return layer.segment_bounds(index); }
        // The active pet ordinal the Pet layer shows.
        size_t shown_pet() const { return pet; }
        // The open popup's slot; NONE while closed.
        const Selection& selection() const { return selected; }
        bool popup_open() const { return selected.tab != InventoryType::NONE; }
        const ItemCard& item_card() const { return card; }
        // The equipped item's card shown beside an equippable item, if any.
        bool comparing() const { return compare_id != 0; }
        const ItemCard& compare_card() const { return compare; }

    private:
        // SCROLL waits for a Legendary Spirit target: the next press on equipment applies the scroll.
        enum class Action { NONE, EQUIP, USE, UNEQUIP, SIT, SET_UP_SHOP, PLAY, SCROLL, SUMMON, EFFECT };

        struct GridItem
        {
            std::unique_ptr<Icon> icon;
            Texture texture;
            Text count;
        };

        void open_popup(const Selection& slot, Point<int16_t> position);
        void close_popup();
        void refresh_popup();
        void layout_popup();
        void layout_footer();
        void switch_layer(size_t index);
        // Shows the next summoned pet on the Pet layer.
        void next_pet();
        // Pet name and stats lines, and the Pet layer's buttons.
        void sync_pet();
        void draw_pet() const;
        void sync_buttons();
        Action action_for(const Selection& slot) const;
        void run(Action action, const Selection& slot);
        void drop(const Selection& slot);
        Selection selection_at(Point<int16_t> position) const;
        int32_t count_of(const Selection& slot) const;
        void update_counts();
        void show_item(int16_t slot);
        void clear_tooltip();
        void load_icons();
        Point<int16_t> icon_position(int16_t slot) const;
        Icon* get_icon(int16_t slot) const;

        class ItemIcon : public Icon::Type
        {
        public:
            ItemIcon(InventoryType::Id sourcetab, Equipslot::Id eqsource, int16_t source, int32_t itemid,
                const Inventory& inventory);

            void drop_on_stage() const override;
            void drop_on_equips(Equipslot::Id eqslot) const override;
            void drop_on_items(InventoryType::Id tab, Equipslot::Id, int16_t slot, bool) const override;
            void drop_on_bindings(Point<int16_t> cursorposition, bool remove) const override;
            Keyboard::Mapping get_key_mapping() const override;

        private:
            InventoryType::Id sourcetab;
            Equipslot::Id eqsource;
            int16_t source;
            int32_t item_id;
            const Inventory& inventory;
        };

        const Inventory& inventory;
        const CharLook* look;
        const CharStats* stats;
        UIEquipInventory equips;
        SegmentedControl layer{{"Equipment", "Cash", "Pet"}};

        Texture projectile;
        Text mesos;
        Text used;
        Text name;
        Text level;
        // The shown pet's name, level, closeness and fullness lines.
        std::array<Text, 4> pet_lines;
        size_t pet = 0;
        // Occupied-slot count per tab.
        std::array<Text, TAB_COUNT> counts;
        PanelScroll scroll;
        std::map<int16_t, GridItem> items;

        // Geometry in screen pixels, set by layout_content.
        Rectangle<int16_t> left;
        Rectangle<int16_t> right;
        Rectangle<int16_t> strip;
        Rectangle<int16_t> footer;
        Rectangle<int16_t> bar;
        Point<int16_t> origin;
        int16_t cell = 0;
        int16_t gap = 0;
        size_t cols = 1;
        size_t rows = 1;
        size_t tab = 0;

        Selection selected;
        Selection hovered;
        ItemCard card;
        ItemCard compare;
        int32_t shown_id = 0;
        int32_t shown_count = 0;
        int32_t compare_id = 0;
        Action action = Action::NONE;
        // USE slot of the scroll waiting for its target, or 0.
        int16_t scrolling = 0;
        uint64_t opened_press = 0;
        Point<int16_t> opened_at;

        InventoryType::Id newtab = InventoryType::NONE;
        int16_t newslot = 0;
        bool sort_ready = false;
        bool stale = true;
        bool counts_stale = true;
    };
}
