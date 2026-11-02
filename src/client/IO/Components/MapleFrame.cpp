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
#include "MapleFrame.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    MapleFrame::MapleFrame(nl::node src)
    {
        center = src["c"];
        east = src["e"];
        northeast = src["ne"];
        north = src["n"];
        northwest = src["nw"];
        west = src["w"];
        southwest = src["sw"];
        south = src["s"];
        southeast = src["se"];

        xtile = std::max<int16_t>(north.width(), 1);
        ytile = std::max<int16_t>(west.height(), 1);
    }

    MapleFrame::MapleFrame() {}

    template<typename F>
    void MapleFrame::for_each_tile(Point<int16_t> position, int16_t rwidth, int16_t rheight, F&& visit) const
    {
        int16_t numhor = rwidth / xtile + 2;
        int16_t numver = rheight / ytile;
        int16_t width = numhor * xtile;
        int16_t height = numver * ytile;
        int16_t left = position.x() - width / 2;
        int16_t top = position.y() - height;
        int16_t right = left + width;
        int16_t bottom = top + height;

        visit(northwest, { left, top });
        visit(southwest, { left, bottom });
        for (int16_t y = top; y < bottom; y += ytile)
        {
            visit(west, { left, y });
            visit(east, { right, y });
        }
        visit(center, { { left, top }, { width, height } });
        for (int16_t x = left; x < right; x += xtile)
        {
            visit(north, { x, top });
            visit(south, { x, bottom });
        }
        visit(northeast, { right, top });
        visit(southeast, { right, bottom });
    }

    void MapleFrame::draw(Point<int16_t> position, int16_t rwidth, int16_t rheight) const
    {
        for_each_tile(position, rwidth, rheight, [](const Texture& texture, const DrawArgument& args)
        {
            texture.draw(args);
        });
    }

    void MapleFrame::draw_border(Point<int16_t> position, int16_t rwidth, int16_t rheight) const
    {
        for_each_tile(position, rwidth, rheight, [this](const Texture& texture, const DrawArgument& args)
        {
            if (&texture != &center) texture.draw(args);
        });
    }

    Rectangle<int16_t> MapleFrame::bounds(Point<int16_t> position, int16_t rwidth, int16_t rheight) const
    {
        Rectangle<int16_t> result;
        bool found = false;
        auto include = [&](const Texture& texture, const DrawArgument& args)
        {
            if (!texture.is_valid()) return;
            const auto rect = args.get_rectangle(texture.get_origin(), texture.get_dimensions());
            if (!found)
            {
                result = rect;
                found = true;
            }
            else
            {
                result = {std::min(result.l(), rect.l()), std::max(result.r(), rect.r()),
                    std::min(result.t(), rect.t()), std::max(result.b(), rect.b())};
            }
        };

        for_each_tile(position, rwidth, rheight, include);
        return found ? result : Rectangle<int16_t>(position, position);
    }
}
