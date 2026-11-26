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
#include "../Components/PanelControls.h"
#include "../Components/UIIcons.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr std::array<UIIcons::Glyph, UnifiedHudLayout::ICON_BUTTONS> GLYPHS{
            UIIcons::Glyph::MENU, UIIcons::Glyph::INVENTORY, UIIcons::Glyph::QUESTS, UIIcons::Glyph::CASH_SHOP};
        constexpr std::array<KeyAction::Id, UnifiedHudLayout::ICON_BUTTONS> MENUS{
            KeyAction::MAINMENU, KeyAction::INVENTORY, KeyAction::QUESTLOG, KeyAction::CASHSHOP};

        void release_pressed(std::map<uint16_t, std::unique_ptr<Button>>& buttons, Button::State next)
        {
            for (auto& button : buttons)
                if (button.second->get_state() == Button::PRESSED) button.second->set_state(next);
        }
    }

    UIHudButtons::UIHudButtons(const Keyboard& in_keyboard) : UIElement({}, {}), keyboard(in_keyboard)
    {
        for (uint16_t id = 0; id < GLYPHS.size(); ++id)
            buttons[id] = std::make_unique<GlyphButton>(GLYPHS[id]);
        update_layout();
        update_keys();
    }

    void UIHudButtons::draw(float alpha) const
    {
        draw_buttons(alpha);
        // Chips sit on the top left of the 28 px glyph, not the larger hit box; touch has no keys to show.
        if (Constants::touch_first()) return;
        for (size_t i = 0; i < areas.size(); ++i)
            if (!areas[i].empty() && !key_labels[i].empty())
                draw_key_chip(UIIcons::centered_square(areas[i], Constants::ui_pixels(28)), key_labels[i], true);
    }

    void UIHudButtons::update()
    {
        UIElement::update();
        update_layout();
        update_keys();
    }

    void UIHudButtons::update_keys()
    {
        std::array<int32_t, UnifiedHudLayout::ICON_BUTTONS> found{};
        for (const auto& [key, mapping] : keyboard.get_maplekeys())
            for (size_t i = 0; i < MENUS.size(); ++i)
                if (!found[i] && mapping == Keyboard::Mapping(KeyType::MENU, MENUS[i])) found[i] = key;
        for (size_t i = 0; i < found.size(); ++i)
        {
            if (found[i] == keys[i]) continue;
            keys[i] = found[i];
            key_labels[i] = {Text::A11B, Text::LEFT, Text::WHITE,
                found[i] ? Keyboard::display_name(static_cast<uint8_t>(found[i])) : ""};
        }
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
            static_cast<GlyphButton&>(*buttons.at(id)).place(areas[id]);
    }
}
