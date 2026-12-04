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
        // CSS pixel metrics of a list card: padding, a 48 px icon well, and 16 px text lines.
        constexpr double ROW = 68;
        constexpr double GAP = 6;
        constexpr double BAR = 12;
        constexpr double PAD = 10;
        constexpr double WELL = 48;
        constexpr double LINE = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rectangle<int16_t> make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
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

    void PanelList::set_area(const Rectangle<int16_t>& area, int16_t row, bool show_wells)
    {
        row_height = row > 0 ? row : px(ROW);
        wells = show_wells;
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
        const int well = wells ? px(WELL) + px(PAD) : 0;
        const int text_width = std::max(0, list.width() - well - 2 * px(PAD) - action_width);
        lines.clear();
        lines.reserve(rows.size());
        for (const auto& row : rows)
        {
            Line line{{row.tag.empty() ? Text::A12M : Text::A13B, Text::LEFT, Text::WHITE, row.name},
                {Text::A11B, Text::LEFT, Text::WHITE, row.detail}, {Text::A11M, Text::LEFT, Text::WHITE, row.note},
                {Text::A11M, Text::LEFT, Text::WHITE, row.description},
                {Text::A11B, Text::LEFT, Text::WHITE, row.count > 1 ? std::to_string(row.count) : ""},
                {Text::A12M, Text::LEFT, Text::WHITE, row.tag}};
            fit_text(line.tag, static_cast<int16_t>(text_width));
            fit_text(line.name, static_cast<int16_t>(text_width));
            fit_text(line.detail, static_cast<int16_t>(text_width));
            fit_text(line.note, static_cast<int16_t>(std::max(0, text_width - line.detail.width() - px(PAD))));
            fit_text(line.description, static_cast<int16_t>(text_width));
            lines.push_back(std::move(line));
        }
    }

    void PanelList::set_action_width(int16_t width)
    {
        action_width = std::max<int16_t>(0, width);
        build_lines();
    }

    Rectangle<int16_t> PanelList::action_bounds(size_t index) const
    {
        const auto card = row_bounds(index);
        if (card.width() <= 0 || action_width <= 0) return {};
        const int pad = px(PAD);
        return make_rect(card.r() - pad - action_width, card.r() - pad, card.t() + pad, card.b() - pad);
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

    Rectangle<int16_t> PanelList::icon_bounds(size_t index) const
    {
        const auto card = row_bounds(index);
        if (!wells || card.empty()) return {};
        const int well = px(WELL), top = card.t() + (card.height() - well) / 2, left = card.l() + px(PAD);
        return make_rect(left, left + well, top, top + well);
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
        const int pad = px(PAD), line = px(LINE);
        for (size_t i = scroll.first(); i < rows.size() && i < scroll.first() + visible_rows; ++i)
        {
            const auto card = row_bounds(i);
            const bool chosen = static_cast<int>(i) == selection;
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                chosen ? UIStyle::shade(UIStyle::SELECTED, -0.2f) : UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, chosen ? UIStyle::SELECTED : UIStyle::CARD);

            const auto& text = lines[i];
            int left = card.l() + pad;
            if (wells)
            {
                const auto icon_well = icon_bounds(i);
                UIStyle::draw_rounded(icon_well, UIStyle::SLOT_RADIUS, UIStyle::WELL);
                if (rows[i].icon.is_valid())
                    rows[i].icon.draw(Point<int16_t>(icon_well.get_horizontal().center(),
                        icon_well.get_vertical().center()) - rows[i].icon.get_dimensions() / 2 + rows[i].icon.get_origin());
                draw_text_in(text.count, make_rect(icon_well.l(), icon_well.r() - 2, icon_well.b() - line,
                    icon_well.b() - 1), Text::RIGHT, Color::WHITE, true);
                left = icon_well.r() + pad;
            }

            // Tag, title, the meta line, and the description, stacked and centred beside the well.
            const int count = !text.tag.empty() + 1 + (!text.detail.empty() || !text.note.empty()) +
                !text.description.empty();
            const int right = card.r() - pad - action_width;
            int y = card.t() + (card.height() - count * line) / 2;
            if (!text.tag.empty())
            {
                draw_text_in(text.tag, make_rect(left, right, y, y + line), Text::LEFT, UIStyle::TEXT_MUTED);
                y += line;
            }
            draw_text_in(text.name, make_rect(left, right, y, y + line), Text::LEFT, UIStyle::TEXT);
            if (!text.detail.empty() || !text.note.empty())
            {
                y += line;
                draw_text_in(text.detail, make_rect(left, right, y, y + line), Text::LEFT, UIStyle::ORANGE);
                const int note = left + text.detail.width() + (text.detail.empty() ? 0 : pad);
                draw_text_in(text.note, make_rect(note, right, y, y + line), Text::LEFT, UIStyle::TEXT);
            }
            if (!text.description.empty())
            {
                y += line;
                draw_text_in(text.description, make_rect(left, right, y, y + line), Text::LEFT, UIStyle::TEXT_MUTED);
            }
        }
        scroll.draw();
    }
}
