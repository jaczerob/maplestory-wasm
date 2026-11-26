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
#include "UIHudButtons.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../Components/UIStyle.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr std::array<const char*, UnifiedHudLayout::ICON_BUTTONS> ART{
            "BtMenu", "BtInven", "BtQuest", "BtCashShop"};
        constexpr std::array<KeyAction::Id, UnifiedHudLayout::ICON_BUTTONS> MENUS{
            KeyAction::MAINMENU, KeyAction::INVENTORY, KeyAction::QUESTLOG, KeyAction::CASHSHOP};
    }

    UIHudButtons::UIHudButtons() : UIElement({}, {})
    {
        const nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        for (uint16_t id = 0; id < ART.size(); ++id)
            buttons[id] = std::make_unique<MapleButton>(mainbar[ART[id]]);
        update_layout();
    }

    void UIHudButtons::draw(float alpha) const
    {
        for (const auto& area : areas)
        {
            if (area.width() <= 0) continue;
            UIStyle::draw_circle(area, UIStyle::PANEL);
            UIStyle::draw_ring(area, UIStyle::BORDER, UIStyle::PANEL_BORDER);
        }
        draw_buttons(alpha);
    }

    void UIHudButtons::update()
    {
        UIElement::update();
        update_layout();
    }

    void UIHudButtons::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIHudButtons::is_in_range(Point<int16_t> cursorpos) const
    {
        return std::any_of(areas.begin(), areas.end(), [cursorpos](const auto& area) {
            return area.contains(cursorpos);
        });
    }

    UIElement::Type UIHudButtons::get_type() const
    {
        return TYPE;
    }

    Point<int16_t> UIHudButtons::menu_anchor() const
    {
        const auto& menu = areas[UnifiedHudLayout::MENU];
        return {menu.get_horizontal().center(), menu.get_vertical().center()};
    }

    Point<int16_t> UIHudButtons::system_menu_anchor() const
    {
        return menu_anchor();
    }

    Button::State UIHudButtons::button_pressed(uint16_t id)
    {
        if (id < MENUS.size()) UI::get().send_menu(MENUS[id]);
        return Button::NORMAL;
    }

    void UIHudButtons::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        if (areas == layout.icon_buttons) return;
        areas = layout.icon_buttons;
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
        for (uint16_t id = 0; id < areas.size(); ++id)
            static_cast<MapleButton&>(*buttons.at(id)).fit(areas[id]);
    }
}
