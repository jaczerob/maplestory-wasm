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
#include "../Components/Icon.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Graphics/Text.h"

#include <map>

namespace jrc
{
    // The Item inventory: one tab per inventory type over a scrollable item grid.
    class UIItemInventory : public UIPanel
    {
    public:
        static constexpr Type TYPE = ITEMINVENTORY;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        explicit UIItemInventory(const Inventory& inventory);

        void update() override;
        void toggle_active() override;
        void doubleclick(Point<int16_t> position) override;
        void send_icon(const Icon& icon, Point<int16_t> position) override;
        void send_scroll(double yoffset) override;

        // Icons are rebuilt on the next update; packet handlers never load assets.
        void modify(InventoryType::Id type, int16_t pos, int8_t mode, int16_t arg);
        void enable_sort();
        void enable_gather();

    protected:
        enum Buttons : uint16_t { BT_GATHER, BT_SORT };

        void close() override;
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> position) override;
        bool remove_window_cursor(bool down, Point<int16_t> position) override;

        InventoryType::Id current_tab() const;
        size_t columns() const { return cols; }
        size_t visible_rows() const { return rows; }
        // Screen rectangle of a slot in view; empty when it is scrolled out.
        Rectangle<int16_t> slot_bounds(int16_t slot) const;
        // Slot number under a screen point, or 0.
        int16_t slot_at(Point<int16_t> position) const;
        size_t first_row() const { return scroll.first(); }

    private:
        void show_item(int16_t slot);
        void clear_tooltip();
        void load_icons();
        void update_slot(int16_t slot);
        Point<int16_t> icon_position(int16_t slot) const;
        Icon* get_icon(int16_t slot);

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

        Texture projectile;
        Text mesolabel;
        PanelScroll scroll;

        std::map<int16_t, std::unique_ptr<Icon>> icons;

        // Grid geometry in screen pixels, set by layout_content.
        Point<int16_t> origin;
        int16_t cell = 0;
        int16_t gap = 0;
        size_t cols = 1;
        size_t rows = 1;
        Rectangle<int16_t> footer;

        InventoryType::Id newtab = InventoryType::NONE;
        int16_t newslot = 0;
        bool stale = true;
    };
}
