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
#include "MapleButton.h"

#include <algorithm>

namespace jrc
{
    MapleButton::MapleButton(nl::node src, Point<int16_t> pos)
    {
        textures[PRESSED] = src["pressed"]["0"];
        textures[MOUSEOVER] = src["mouseOver"]["0"];
        textures[NORMAL] = src["normal"]["0"];
        textures[DISABLED] = src["disabled"]["0"];
        position = pos;
        state = NORMAL;
        active = true;
    }

    MapleButton::MapleButton(nl::node src, int16_t x, int16_t y)
        : MapleButton(src, Point<int16_t>(x, y)) {}

    MapleButton::MapleButton(nl::node src)
        : MapleButton(src, Point<int16_t>()) {}

    MapleButton::MapleButton(nl::node src, Point<int16_t> pos, Point<int16_t> target_size)
        : MapleButton(src, pos)
    {
        set_size(target_size);
    }

    void MapleButton::set_size(Point<int16_t> target_size)
    {
        size = {std::max<int16_t>(0, target_size.x()), std::max<int16_t>(0, target_size.y())};
    }

    void MapleButton::fit(const Rectangle<int16_t>& area)
    {
        set_position({});
        set_size({});
        const auto native = bounds({});
        active = native.width() > 0 && native.height() > 0 && area.width() > 0 && area.height() > 0;
        if (!active) return;
        const float scale = std::min(static_cast<float>(area.width()) / native.width(),
            static_cast<float>(area.height()) / native.height());
        const Point<int16_t> padding{
            static_cast<int16_t>((area.width() - static_cast<int>(native.width() * scale) + 1) / 2),
            static_cast<int16_t>((area.height() - static_cast<int>(native.height() * scale) + 1) / 2)};
        set_size(area.getrb() - area.getlt() - padding - padding);
        set_touch_padding(padding);
        set_position(area.getlt() + padding - native.getlt());
    }

    void MapleButton::draw(Point<int16_t> parentpos) const
    {
        if (active)
        {
            // Anchor all states to the NORMAL state's origin to avoid visual
            // "teleporting" when state textures have different origins.
            Point<int16_t> normal_origin = textures[NORMAL].get_origin();
            Point<int16_t> state_origin = textures[state].get_origin();
            textures[state].draw({position + parentpos + state_origin - normal_origin, size});
        }
    }

    Rectangle<int16_t> MapleButton::bounds(Point<int16_t> parentpos) const
    {
        // Keep hit-testing stable across states to prevent hover/click flicker
        // when state textures differ in origin/dimensions.
        auto lt = parentpos + position - textures[NORMAL].get_origin();
        const auto native_size = textures[NORMAL].get_dimensions();
        auto rb = lt + Point<int16_t>(size.x() ? size.x() : native_size.x(),
                                     size.y() ? size.y() : native_size.y());
        return Rectangle<int16_t>(lt, rb);
    }
}
