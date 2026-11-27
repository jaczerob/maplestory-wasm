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
#include "Text.h"

#include <array>
#include <string>

namespace jrc
{
    namespace TextLayout
    {
        // Advance of each ASCII code in UI pixels, fractions kept.
        using Advances = std::array<float, 128>;

        inline float advance(const Advances& advances, unsigned char code)
        {
            return advances[code < advances.size() ? code : '?'];
        }

        // Lays text out from fractional advances, wrapping at maxwidth (0 means 800).
        // Formatted text reads Maple's \n, \r and #k #b #r #c codes; widths round to whole pixels.
        Text::Layout build(const std::string& text, const Advances& advances, int16_t linespace,
            Text::Alignment alignment, int16_t maxwidth, bool formatted);
    }
}
