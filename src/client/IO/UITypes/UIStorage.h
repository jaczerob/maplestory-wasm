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
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"
#include "../Components/SlotGrid.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Character/Inventory/InventoryType.h"
#include "../../Graphics/Text.h"
#include "../../Template/EnumMap.h"

#include <array>
#include <cstdint>
#include <vector>

namespace jrc
{
    // NPC storage: the storage grid with Retrieve and Sort beside the Bag grid with Store, mesos chips with Withdraw
    // and Deposit above each grid, and one tab strip for both.
    class UIStorage : public UIPanel
    {
    public:
        struct ItemEntry
        {
            int32_t itemid = 0;
            int32_t count = 0;
        };

        static constexpr Type TYPE = STORAGE;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = true;

        explicit UIStorage(const Inventory& inventory);

        void update() override;
        void send_scroll(double yoffset) override;
        void rightclick(Point<int16_t> cursorpos) override;

        // Packet handlers: these open and fill storage without reading NX data.
        void open(int32_t npcid, uint8_t slots, int32_t meso);
        void set_items_for_all(const EnumMap<InventoryType::Id, std::vector<ItemEntry>>& items);
        void set_items_for_tab(InventoryType::Id type, const std::vector<ItemEntry>& items);
        void set_slots(uint8_t value);
        void set_meso(int32_t meso);
        void modify(InventoryType::Id type);

    protected:
        enum Buttons : uint16_t { TAKE, SORT, TAKE_MESOS, STORE, STORE_MESOS };

        // Closes and tells the server the storage was left.
        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        InventoryType::Id current_tab() const { return ITEM_TABS[selected_tab()]; }
        // Storage pane, Bag pane.
        const std::array<Rectangle<int16_t>, 2>& storage_panes() const { return views; }
        SlotGrid stored;
        SlotGrid carried;

    private:
        void clear_tooltip();
        void show_item(int index, bool storage_side);
        void refresh_inventory_tab();
        void refresh_actions();

        void request_take_selected();
        void request_store_selected();
        void request_meso_change(bool store_to_storage);

        const Inventory& inventory;
        EnumMap<InventoryType::Id, std::vector<ItemEntry>> storage_items;
        std::vector<InventoryItem> carried_items;

        Text storage_label;
        Text inventory_label;
        Text storage_mesos;
        Text carried_mesos;
        Text slots_label;
        std::array<Rectangle<int16_t>, 2> views;
        Point<int16_t> last_cursor;
        uint64_t row_press = 0;
        bool stale = true;

        int32_t storage_meso = 0;
        uint8_t slots = 0;
    };
}
