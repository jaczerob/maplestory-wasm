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

#include "../../Constants.h"
#include "../../Graphics/Texture.h"

#include <unordered_map>
#include <utility>
#include <vector>

namespace jrc
{
    // A buff's icon in a size x size square, shaded from the bottom as its time runs out; it blinks near the end.
    class BuffIcon
    {
    public:
        BuffIcon(int32_t buff, int32_t dur);

        void draw(const Rectangle<int16_t>& bounds, float alpha) const;
        // Loads the icon on first call; true once the buff has expired.
        bool update();
        // Shades the spent share (0 to 1) of a gauge, such as Battleship durability, instead of time.
        void set_gauge(float spent) { gauge = spent; }

    private:
        static const uint16_t FLASH_TIME = 3'000;

        Texture icon;
        bool loaded = false;
        int32_t buffid;
        int32_t total;
        int32_t duration;
        Linear<float> opacity;
        float opcstep;
        float gauge = -1.0f;
    };


    class UIBuffList : public UIElement
    {
    public:
        static constexpr Type TYPE = BUFFLIST;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UIBuffList();

        void draw(float inter) const override;
        void update() override;
        bool is_in_range(Point<int16_t> cursorposition) const override;
        CursorResult send_cursor(bool pressed, Point<int16_t> position) override;
        // Right-click, or a long press on touch, cancels the buff under the cursor (v83 CANCEL_BUFF).
        void rightclick(Point<int16_t> position) override;

        void add_buff(int32_t buffid, int32_t duration);
        void remove_buff(int32_t buffid);
        // Shades a shown buff's icon by a gauge's spent share; unknown buffs are ignored.
        void set_gauge(int32_t buffid, float spent);
        // The buff whose icon covers position, or zero.
        int32_t buff_at(Point<int16_t> position) const;

    private:
        // Each shown icon's buff and screen bounds.
        std::vector<std::pair<int32_t, Rectangle<int16_t>>> placed() const;

        std::unordered_map<int32_t, BuffIcon> icons;
    };
}
