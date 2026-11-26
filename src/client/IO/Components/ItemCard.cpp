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
#include "ItemCard.h"

#include "PanelControls.h"
#include "PanelList.h"
#include "TextFit.h"
#include "UIStyle.h"

#include "../../Constants.h"
#include "../../Data/EquipData.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double PAD = 16;
        constexpr double SLOT = 52;
        constexpr double CLOSE = 44;
        constexpr double LINE = 20;
        constexpr double ACTION_PAD = 12;
        constexpr double BUTTON = 36;
        constexpr double TOUCH_BUTTON = 44;
        constexpr double MIN_WRAP = 40;

        constexpr std::pair<Maplestat::Id, const char*> REQUIREMENTS[] = {{Maplestat::LEVEL, "Lv."},
            {Maplestat::STR, "STR"}, {Maplestat::DEX, "DEX"}, {Maplestat::INT, "INT"}, {Maplestat::LUK, "LUK"}};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // "ONE-HANDED SWORD" as "One-Handed Sword".
        std::string title_case(std::string text)
        {
            bool start = true;
            for (char& c : text)
            {
                c = static_cast<char>(start ? std::toupper(static_cast<unsigned char>(c)) :
                    std::tolower(static_cast<unsigned char>(c)));
                start = c == ' ' || c == '-';
            }
            return text;
        }

        const char* tab_label(int32_t item_id)
        {
            const auto type = InventoryType::by_item_id(item_id);
            for (size_t i = 0; i < ITEM_TABS.size(); ++i)
                if (ITEM_TABS[i] == type) return ITEM_TAB_LABELS[i];
            return "";
        }
    }

    void ItemCard::set_item(int32_t item_id, int32_t amount, const std::string& note)
    {
        const ItemData& data = ItemData::get(item_id);
        icon = data.get_icon(false);
        count = Text(Text::A11B, Text::LEFT, Text::WHITE, amount > 1 ? std::to_string(amount) : "");
        caption = Text(Text::A11M, Text::LEFT, Text::WHITE, note);
        full_name = data.get_name();
        full_description = data.get_desc();

        lines.clear();
        const auto line = [this](const std::string& text) { lines.emplace_back(Text::A12M, Text::LEFT, Text::WHITE, text); };
        const bool equip = item_id / 1000000 == 1;
        if (const EquipData* gear = equip ? &EquipData::get(item_id) : nullptr; gear && gear->is_valid())
        {
            line("Type: " + title_case(gear->get_type()));
            for (const auto& [stat, label] : REQUIREMENTS)
                if (const int16_t value = gear->get_reqstat(stat); value > 0)
                    line(std::string("Req. ") + label + " " + std::to_string(value));
        }
        else
            line(std::string("Type: ") + tab_label(item_id));
        set_area(card, actions);
    }

    void ItemCard::set_area(const Rect& bounds, bool with_actions)
    {
        card = bounds;
        actions = with_actions;
        name = Text(Text::A13B, Text::LEFT, Text::WHITE, full_name);
        fit_text(name, static_cast<int16_t>(std::max(0, close_area().l() - slot().r() - px(PAD))));
        description = Text(Text::A12M, Text::LEFT, Text::WHITE, full_description,
            static_cast<uint16_t>(std::max<int>(px(MIN_WRAP), card.width() - 2 * px(PAD))));
    }

    Rect ItemCard::header() const
    {
        return make_rect(card.l(), card.r(), card.t(), card.t() + std::min<int>(px(SLOT) + 2 * px(PAD), card.height() / 3));
    }

    Rect ItemCard::slot() const
    {
        const auto head = header();
        const int size = std::max(0, std::min<int>(px(SLOT), head.height() - px(PAD)));
        const int top = head.t() + (head.height() - size) / 2;
        return make_rect(card.l() + px(PAD), card.l() + px(PAD) + size, top, top + size);
    }

    Rect ItemCard::close_area() const
    {
        const auto head = header();
        const int size = std::min<int>(px(CLOSE), head.height());
        return make_rect(head.r() - size, head.r(), head.t(), head.t() + size);
    }

    Rect ItemCard::action_area() const
    {
        if (!actions) return {};
        const int pad = px(ACTION_PAD), height = px(Constants::touch_first() ? TOUCH_BUTTON : BUTTON);
        return make_rect(card.l() + pad, card.r() - pad, card.b() - pad - height, card.b() - pad);
    }

    void ItemCard::draw() const
    {
        if (card.empty()) return;
        const int pad = px(PAD);
        const auto head = header();
        UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::BODY);
        // Square the header's lower corners by overlapping its rounded shape with a plain strip.
        UIStyle::draw_rounded(head, UIStyle::CARD_RADIUS, UIStyle::HEADER);
        UIStyle::draw_rounded(make_rect(head.l(), head.r(), head.b() - UIStyle::CARD_RADIUS, head.b()), 0, UIStyle::HEADER);
        draw_slot(slot(), icon, count, false);

        const int text_l = slot().r() + pad, text_r = close_area().l();
        if (caption.empty())
            draw_text_in(name, make_rect(text_l, text_r, head.t(), head.b()), Text::LEFT);
        else
        {
            const int middle = head.get_vertical().center();
            draw_text_in(name, make_rect(text_l, text_r, head.t(), middle), Text::LEFT);
            draw_text_in(caption, make_rect(text_l, text_r, middle, head.b()), Text::LEFT, UIStyle::NAV_TEXT);
        }

        const auto row = action_area();
        const int bottom = row.empty() ? card.b() - pad : row.t() - px(ACTION_PAD);
        int top = head.b() + pad / 2;
        for (const auto& line : lines)
        {
            draw_text_in(line, make_rect(card.l() + pad, card.r() - pad, top, top + px(LINE)), Text::LEFT, UIStyle::TEXT);
            top += px(LINE);
        }
        top += pad / 2;
        UIStyle::draw_rounded(make_rect(card.l(), card.r(), top, top + 1), 0, UIStyle::DIVIDER);
        top += 1 + pad / 2;
        const auto& font = description.metrics();
        description.draw_clipped(DrawArgument(Point<int16_t>(static_cast<int16_t>(card.l() + pad),
            static_cast<int16_t>(top + font.ascent - font.baseline)), UIStyle::TEXT),
            Range<int16_t>(static_cast<int16_t>(top), static_cast<int16_t>(std::max(top, bottom))));
        if (!row.empty())
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), bottom, bottom + 1), 0, UIStyle::DIVIDER);
    }
}
