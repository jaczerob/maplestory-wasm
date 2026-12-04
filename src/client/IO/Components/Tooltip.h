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
#include "../../Template/Point.h"
#include "../../Template/Rectangle.h"
#include "../../Constants.h"
#include "../../Graphics/Texture.h"

#include <algorithm>
#include <cstdint>


namespace jrc
{
    inline Rectangle<int16_t> tooltip_union(Rectangle<int16_t> a, Rectangle<int16_t> b)
    {
        return {std::min(a.l(), b.l()), std::max(a.r(), b.r()),
            std::min(a.t(), b.t()), std::max(a.b(), b.b())};
    }

    inline Rectangle<int16_t> tooltip_texture_bounds(const Texture& texture, const DrawArgument& args)
    {
        return args.get_rectangle(texture.get_origin(), texture.get_dimensions());
    }

    inline Point<int16_t> tooltip_position(Point<int16_t> cursor, Rectangle<int16_t> bounds)
    {
        constexpr int16_t OFFSET = 16;
        const auto& viewport = Constants::usable_ui();
        int32_t x = cursor.x() + OFFSET - bounds.l();
        int32_t y = cursor.y() + OFFSET - bounds.t();
        if (x + bounds.r() > viewport.r()) x = cursor.x() - OFFSET - bounds.r();
        if (y + bounds.b() > viewport.b()) y = cursor.y() - OFFSET - bounds.b();
        const int32_t min_x = viewport.l() - bounds.l();
        const int32_t min_y = viewport.t() - bounds.t();
        const int32_t max_x = viewport.r() - bounds.r();
        const int32_t max_y = viewport.b() - bounds.b();
        x = min_x <= max_x ? std::clamp(x, min_x, max_x) : min_x;
        y = min_y <= max_y ? std::clamp(y, min_y, max_y) : min_y;
        return {static_cast<int16_t>(x), static_cast<int16_t>(y)};
    }

    /// Interface for tooltips, information windows about something
    /// the mouse cursor is pointed at.
    class Tooltip
    {
    public:
        /// Possible parent UIs for Tooltips.
        enum Parent
        {
            NONE,
            EQUIPINVENTORY,
            ITEMINVENTORY,
            SKILLBOOK,
            SHOP,
            MINIMAP,
            WORLDMAP,
            ACTIONBAR,
            CHAT
        };

        virtual ~Tooltip() = default;

        virtual void draw(Point<int16_t> cursorpos) const = 0;
    };
}
