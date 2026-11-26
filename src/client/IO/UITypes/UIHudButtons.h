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
#include "../UIElement.h"

#include "../Components/UnifiedHudLayout.h"
#include "../../Graphics/Text.h"

namespace jrc
{
    // Top-right glyph buttons: Menu, Inventory, Quests, and Cash Shop, each with its bound key's chip at its top left.
    class UIHudButtons : public UIElement
    {
    public:
        static constexpr Type TYPE = HUDBUTTONS;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        explicit UIHudButtons(const Keyboard& keyboard);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_cursor(bool down, Point<int16_t> cursorpos) override;
        UIElement::Type get_type() const override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        void update_layout();
        // Follows the lowest key bound to each button's menu.
        void update_keys();

        const Keyboard& keyboard;
        std::array<Rectangle<int16_t>, UnifiedHudLayout::ICON_BUTTONS> areas{};
        std::array<int32_t, UnifiedHudLayout::ICON_BUTTONS> keys{};
        std::array<Text, UnifiedHudLayout::ICON_BUTTONS> key_labels;
    };
}
