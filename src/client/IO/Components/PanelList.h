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
#include "PanelScroll.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <array>
#include <string>
#include <vector>

namespace jrc
{
    // Inventory tabs in panel order, shared by the item panels.
    inline constexpr std::array<InventoryType::Id, 5> ITEM_TABS{InventoryType::EQUIP, InventoryType::USE,
        InventoryType::SETUP, InventoryType::ETC, InventoryType::CASH};
    inline constexpr std::array<const char*, 5> ITEM_TAB_LABELS{"Equip", "Use", "Setup", "Etc", "Cash"};

    // An occupied player inventory slot.
    struct InventoryItem
    {
        int32_t id;
        int32_t count;
        int16_t slot;
    };

    // Occupied slots of a tab in slot order; equipment counts as one.
    std::vector<InventoryItem> inventory_items(const Inventory& inventory, InventoryType::Id tab);

    // Selectable list cards (icon well, title, ORANGE meta, second meta, one-line description) over a
    // PanelScroll bar, with an optional actions column at each card's right. A selected card fills SELECTED.
    class PanelList
    {
    public:
        struct Row
        {
            Texture icon;
            std::string name;
            // ORANGE meta, such as a price or "Lv. 3".
            std::string detail;
            // Drawn on the icon when above one.
            int32_t count = 0;
            // Second meta after the detail, such as "Max Lv. 20".
            std::string note;
            std::string description;
            // Muted line above the title, such as a quest's "[Area]"; a tagged title is bold.
            std::string tag;
        };

        // Row with the item's icon and name. Reads ItemData: call from update or draw only.
        static Row item(int32_t id, int32_t count, const std::string& detail = {});
        // "1,234 mesos".
        static std::string mesos(int64_t amount);

        // Screen area of the rows and the bar; row is the card height in UI pixels (0: the default), and
        // wells false drops the icon well for text-only cards.
        void set_area(const Rectangle<int16_t>& area, int16_t row = 0, bool wells = true);
        // Keeps the selection and scroll position while they stay in range.
        void set_rows(const std::vector<Row>& rows);

        size_t size() const { return rows.size(); }
        int selected() const { return selection; }
        // Out-of-range indices clear the selection.
        void select(int index);
        // Row index under a screen point, or -1.
        int row_at(Point<int16_t> pos) const;
        // Screen rectangle of a row; empty when scrolled out.
        Rectangle<int16_t> row_bounds(size_t index) const;
        // Screen rectangle of a row's icon well; empty when scrolled out or without wells.
        Rectangle<int16_t> icon_bounds(size_t index) const;
        // Reserves width (UI pixels) at each card's right for buttons the owner places.
        void set_action_width(int16_t width);
        // Actions column of a row, vertically centred; empty when scrolled out or without an action width.
        Rectangle<int16_t> action_bounds(size_t index) const;
        size_t first() const { return scroll.first(); }
        size_t visible() const { return visible_rows; }

        // Scroll bar input; true when the cursor is on, or dragging, the bar.
        bool cursor(Point<int16_t> pos, bool down) { return scroll.cursor(pos, down); }
        void scroll_wheel(double yoffset) { scroll.scroll_wheel(yoffset); }
        // Back to the top with nothing selected.
        void reset();

        void draw() const;

    private:
        struct Line
        {
            Text name;
            Text detail;
            Text note;
            Text description;
            Text count;
            Text tag;
        };

        void build_lines();

        std::vector<Row> rows;
        std::vector<Line> lines;
        PanelScroll scroll;
        Rectangle<int16_t> list;
        int16_t row_height = 0;
        int16_t gap = 0;
        int16_t action_width = 0;
        size_t visible_rows = 0;
        int selection = -1;
        bool wells = true;
    };
}
