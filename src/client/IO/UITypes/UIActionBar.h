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

#include "../Components/QuickslotModel.h"
#include "../Components/UnifiedHudLayout.h"
#include "../../Character/SkillBook.h"
#include "../../Graphics/Text.h"

#include <map>

namespace jrc
{
    // Desktop row of twelve quickslot cells with key chips, cooldowns, tooltips, and paged with dots.
    // Hidden and inert when touch-first.
    class UIActionBar : public UIElement
    {
    public:
        static constexpr Type TYPE = ACTIONBAR;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        // skills supplies levels for skill tooltips and may be null.
        UIActionBar(const Keyboard& keyboard, const Inventory* inventory, QuickslotModel::Cooldown cooldown,
            const Skillbook* skills = nullptr);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_cursor(bool clicked, Point<int16_t> cursorpos) override;
        void send_icon(const Icon& icon, Point<int16_t> cursorpos) override;
        UIElement::Type get_type() const override;

        // Quickslot shown under cursorpos, or -1.
        int slot_at(Point<int16_t> cursorpos) const;
        // Briefly highlights the cell bound to a pressed keyboard key.
        void flash(uint8_t key);

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons : uint16_t { BT_PREV, BT_NEXT };

        static constexpr int NO_HOVER = -1;

        void update_layout();
        // Moves the hover to slot and shows that binding's tooltip, or clears it.
        void set_hover(int slot);
        void draw_cell(const Rectangle<int16_t>& area, int slot) const;
        // One dot per page under the cells; the current page is ORANGE.
        void draw_page_dots() const;

        QuickslotModel quickslots;
        const Skillbook* skills;
        QuickslotPager pages;
        std::array<Rectangle<int16_t>, UnifiedHudLayout::ACTION_CELLS> cells{};
        std::map<uint8_t, Text> key_labels;
        uint64_t last_press = 0;
        int hover = NO_HOVER;
        uint8_t flash_key = 0;
        int flash_ticks = 0;
    };
}
