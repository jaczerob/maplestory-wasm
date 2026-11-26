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

    private:
        static const uint16_t FLASH_TIME = 3'000;

        Texture icon;
        bool loaded = false;
        int32_t buffid;
        int32_t total;
        int32_t duration;
        Linear<float> opacity;
        float opcstep;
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

        void add_buff(int32_t buffid, int32_t duration);

    private:
        std::unordered_map<int32_t, BuffIcon> icons;
    };
}
