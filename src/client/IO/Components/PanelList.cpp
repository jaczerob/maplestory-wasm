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
#include "PanelList.h"

#include "TextFit.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Util/Misc.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; item icons are 32 UI pixels.
        constexpr double ROW = 44;
        constexpr double GAP = 4;
        constexpr double BAR = 16;
        constexpr double PAD = 6;
        constexpr int16_t ICON = 32;

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    std::vector<InventoryItem> inventory_items(const Inventory& inventory, InventoryType::Id tab)
    {
        std::vector<InventoryItem> items;
        const int16_t slots = inventory.get_slotmax(tab);
        for (int16_t slot = 1; slot <= slots; ++slot)
            if (const int32_t id = inventory.get_item_id(tab, slot))
                items.push_back({id, tab == InventoryType::EQUIP ? 1 : inventory.get_item_count(tab, slot), slot});
        return items;
    }

    PanelList::Row PanelList::item(int32_t id, int32_t count, const std::string& detail)
    {
        const ItemData& data = ItemData::get(id);
        return {data.get_icon(false), data.get_name(), detail, count};
    }

    std::string PanelList::mesos(int64_t amount)
    {
        std::string text = std::to_string(amount);
        string_format::split_number(text);
        return text + " mesos";
    }

    void PanelList::set_area(const Rectangle<int16_t>& area)
    {
        row_height = px(ROW);
        gap = px(GAP);
        const int16_t bar = px(BAR);
        list = {area.l(), static_cast<int16_t>(area.r() - bar - gap), area.t(), area.b()};
        visible_rows = static_cast<size_t>(std::max(1, (area.height() + gap) / (row_height + gap)));
        scroll.set_area({static_cast<int16_t>(area.r() - bar), area.r(), area.t(),
            static_cast<int16_t>(area.t() + visible_rows * (row_height + gap) - gap)});
        scroll.set_extent(rows.size(), visible_rows);
        build_lines();
    }

    void PanelList::set_rows(const std::vector<Row>& new_rows)
    {
        rows = new_rows;
        if (selection >= static_cast<int>(rows.size()))
            selection = -1;
        scroll.set_extent(rows.size(), visible_rows);
        build_lines();
    }

    void PanelList::build_lines()
    {
        const int16_t text_width = std::max<int16_t>(0, list.width() - ICON - 3 * px(PAD));
        lines.clear();
        lines.reserve(rows.size());
        for (const auto& row : rows)
        {
            Line line{{Text::A11M, Text::LEFT, Text::WHITE, row.name}, {Text::A11M, Text::LEFT, Text::YELLOW, row.detail},
                {Text::A11M, Text::RIGHT, Text::WHITE, row.count > 1 ? std::to_string(row.count) : ""}};
            fit_text(line.name, text_width);
            fit_text(line.detail, text_width);
            lines.push_back(std::move(line));
        }
    }

    void PanelList::select(int index)
    {
        selection = index >= 0 && index < static_cast<int>(rows.size()) ? index : -1;
    }

    void PanelList::reset()
    {
        scroll.reset();
        selection = -1;
    }

    Rectangle<int16_t> PanelList::row_bounds(size_t index) const
    {
        if (index < scroll.first() || index >= scroll.first() + visible_rows || index >= rows.size())
            return {};
        const auto top = static_cast<int16_t>(list.t() + (index - scroll.first()) * (row_height + gap));
        return {list.l(), list.r(), top, static_cast<int16_t>(top + row_height)};
    }

    int PanelList::row_at(Point<int16_t> pos) const
    {
        for (size_t i = scroll.first(); i < rows.size() && i < scroll.first() + visible_rows; ++i)
            if (row_bounds(i).contains(pos))
                return static_cast<int>(i);
        return -1;
    }

    void PanelList::draw() const
    {
        const int16_t pad = px(PAD);
        for (size_t i = scroll.first(); i < rows.size() && i < scroll.first() + visible_rows; ++i)
        {
            const auto row = row_bounds(i);
            const bool chosen = static_cast<int>(i) == selection;
            UIStyle::draw_panel(row, UIStyle::CELL_RADIUS, UIStyle::CELL, chosen ? UIStyle::ACCENT : UIStyle::PANEL_BORDER);

            const Point<int16_t> icon(static_cast<int16_t>(row.l() + pad),
                static_cast<int16_t>(row.t() + (row.height() - ICON) / 2));
            if (rows[i].icon.is_valid())
                rows[i].icon.draw(icon + rows[i].icon.get_origin());
            const auto& line = lines[i];
            line.count.draw({static_cast<int16_t>(icon.x() + ICON), static_cast<int16_t>(icon.y() + ICON - line.count.height())});

            const int16_t text_height = line.name.height() + (line.detail.empty() ? 0 : line.detail.height());
            const Point<int16_t> text(static_cast<int16_t>(icon.x() + ICON + pad),
                static_cast<int16_t>(row.t() + (row.height() - text_height) / 2));
            line.name.draw(text);
            line.detail.draw(text + Point<int16_t>(0, line.name.height()));
        }
        scroll.draw();
    }
}
