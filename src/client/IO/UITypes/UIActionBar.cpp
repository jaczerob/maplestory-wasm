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
#include "UIActionBar.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../Components/UIStyle.h"

#include "../../Graphics/Geometry.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    UIActionBar::UIActionBar(const Keyboard& keyboard, const Inventory* inventory, QuickslotModel::Cooldown cooldown)
        : UIElement({}, {}), quickslots(keyboard, inventory, std::move(cooldown))
    {
        const nl::node paging = nl::nx::ui["UIWindow2.img"]["UtilDlgEx"];
        buttons[BT_PREV] = std::make_unique<MapleButton>(paging["BtPrev"]);
        buttons[BT_NEXT] = std::make_unique<MapleButton>(paging["BtNext"]);
        for (int key = 1; key < 256; ++key)
        {
            if (!Keyboard::is_bindable_key(static_cast<uint8_t>(key))) continue;
            const std::string name = Keyboard::display_name(static_cast<uint8_t>(key));
            if (!name.empty())
                key_labels.emplace(static_cast<uint8_t>(key), Text(Text::A11M, Text::CENTER, Text::WHITE, name, 30));
        }
        update_layout();
    }

    void UIActionBar::draw(float alpha) const
    {
        if (Constants::touch_first()) return;
        for (size_t cell = 0; cell < cells.size(); ++cell)
        {
            const auto& area = cells[cell];
            if (area.width() <= 0) continue;
            UIStyle::draw_panel(area, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
            const int slot = pages.slot_at(cell);
            if (slot < 0) continue;

            const Point<int16_t> icon_position(static_cast<int16_t>(area.l() + (area.width() - 32) / 2),
                static_cast<int16_t>(area.t() + (area.height() - 32) / 2));
            if (const auto* icon = quickslots.icon(slot)) icon->draw(icon_position);
            if (!quickslots.usable(slot) && quickslots.mapping(slot).type != KeyType::NONE)
                ColorBox(area.width(), area.height(), Geometry::BLACK, 0.5f).draw(area.getlt());
            if (auto label = key_labels.find(quickslots.key(slot)); label != key_labels.end())
            {
                ColorBox(area.width(), 14, Geometry::BLACK, 0.6f).draw(area.getlt());
                label->second.draw({area.get_horizontal().center(), static_cast<int16_t>(area.t() + 12 - label->second.height())});
            }
            const auto cooldown = quickslots.cooldown(slot);
            const auto value = cooldown > 0 ? cooldown : quickslots.count(slot);
            if (value < 0) continue;
            Text count(Text::A11M, Text::RIGHT, Text::WHITE, std::to_string(value));
            count.draw({static_cast<int16_t>(area.r() - 2), static_cast<int16_t>(area.b() - count.height())});
        }
        draw_buttons(alpha);
    }

    void UIActionBar::update()
    {
        UIElement::update();
        update_layout();
    }

    void UIActionBar::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIActionBar::is_in_range(Point<int16_t> cursorpos) const
    {
        if (Constants::touch_first()) return false;
        if (std::any_of(cells.begin(), cells.end(), [cursorpos](const auto& cell) { return cell.contains(cursorpos); }))
            return true;
        for (const auto& [_, button] : buttons)
            if (button->is_active() && button->bounds(position).contains(cursorpos)) return true;
        return false;
    }

    UIElement::CursorResult UIActionBar::send_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (CursorResult result = UIElement::send_cursor(pressed, cursorpos)) return result;
        const int slot = slot_at(cursorpos);
        if (slot < 0) return {Cursor::IDLE, is_in_range(cursorpos)};
        const auto press = UI::get().get_cursor_press_id();
        if (pressed && press != last_press)
        {
            last_press = press;
            quickslots.activate(slot, [](KeyType::Id type, int32_t action, bool down) {
                return UI::get().send_action(type, action, down);
            });
        }
        return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    void UIActionBar::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        if (const int slot = slot_at(cursorpos); slot >= 0)
            quickslots.bind(slot, icon.get_key_mapping());
    }

    UIElement::Type UIActionBar::get_type() const
    {
        return TYPE;
    }

    int UIActionBar::slot_at(Point<int16_t> cursorpos) const
    {
        if (Constants::touch_first()) return -1;
        for (size_t cell = 0; cell < cells.size(); ++cell)
            if (cells[cell].contains(cursorpos)) return pages.slot_at(cell);
        return -1;
    }

    Button::State UIActionBar::button_pressed(uint16_t id)
    {
        pages.step(quickslots, id == BT_PREV ? -1 : 1);
        return Button::NORMAL;
    }

    void UIActionBar::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        quickslots.update();
        pages.refresh(quickslots, UnifiedHudLayout::ACTION_CELLS);
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
        cells = layout.action_cells;
        auto& prev = static_cast<MapleButton&>(*buttons.at(BT_PREV));
        auto& next = static_cast<MapleButton&>(*buttons.at(BT_NEXT));
        prev.fit(layout.action_prev);
        next.fit(layout.action_next);
        prev.set_active(prev.is_active() && pages.paged());
        next.set_active(next.is_active() && pages.paged());
    }
}
