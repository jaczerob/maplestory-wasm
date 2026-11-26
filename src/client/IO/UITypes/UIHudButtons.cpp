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

        // Round UIStyle button: the whole circle is the target, the existing icon art sits inside it.
        class RoundButton : public MapleButton
        {
        public:
            using MapleButton::MapleButton;

            void place(const Rectangle<int16_t>& circle_area)
            {
                circle = {};
                const auto inset = static_cast<int16_t>(circle_area.width() / 4);
                fit({static_cast<int16_t>(circle_area.l() + inset), static_cast<int16_t>(circle_area.r() - inset),
                    static_cast<int16_t>(circle_area.t() + inset), static_cast<int16_t>(circle_area.b() - inset)});
                set_touch_padding({});
                circle = circle_area;
                active = active && !circle.empty();
            }

            void draw(Point<int16_t> parent) const override
            {
                if (!active || circle.empty()) return;
                const Rectangle<int16_t> area{circle.getlt() + parent, circle.getrb() + parent};
                const bool idle = state != MOUSEOVER && state != PRESSED;
                UIStyle::draw_circle(area, state == PRESSED ? UIStyle::BUTTON_PRESSED :
                    state == MOUSEOVER ? UIStyle::BUTTON_HOVER : UIStyle::PANEL);
                UIStyle::draw_ring(area, UIStyle::BORDER, idle ? UIStyle::PANEL_BORDER : UIStyle::ACCENT);
                MapleButton::draw(parent);
            }

            Rectangle<int16_t> bounds(Point<int16_t> parent) const override
            {
                if (circle.empty()) return MapleButton::bounds(parent);
                return {circle.getlt() + parent, circle.getrb() + parent};
            }

        private:
            Rectangle<int16_t> circle;
        };

        void release_pressed(std::map<uint16_t, std::unique_ptr<Button>>& buttons, Button::State next)
        {
            for (auto& button : buttons)
                if (button.second->get_state() == Button::PRESSED) button.second->set_state(next);
        }
    }

    UIHudButtons::UIHudButtons() : UIElement({}, {})
    {
        const nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        for (uint16_t id = 0; id < ART.size(); ++id)
        {
            auto button = std::make_unique<RoundButton>(mainbar[ART[id]]);
            button->place({});
            buttons[id] = std::move(button);
        }
        update_layout();
    }

    void UIHudButtons::draw(float alpha) const
    {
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

    UIElement::CursorResult UIHudButtons::send_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!down) release_pressed(buttons, Button::MOUSEOVER);
        return UIElement::send_cursor(down, cursorpos);
    }

    bool UIHudButtons::remove_cursor(bool down, Point<int16_t> cursorpos)
    {
        release_pressed(buttons, Button::NORMAL);
        return UIElement::remove_cursor(down, cursorpos);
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
        return Button::PRESSED;
    }

    void UIHudButtons::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        if (areas == layout.icon_buttons) return;
        areas = layout.icon_buttons;
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
        for (uint16_t id = 0; id < areas.size(); ++id)
            static_cast<RoundButton&>(*buttons.at(id)).place(areas[id]);
    }
}
