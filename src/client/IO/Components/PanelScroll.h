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
#include "UIStyle.h"

#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace jrc
{
    // Row scroll position with a code-drawn, draggable bar.
    class PanelScroll
    {
    public:
        void set_area(const Rectangle<int16_t>& bar) { area = bar; }

        void set_extent(size_t total_rows, size_t visible_rows)
        {
            total = total_rows;
            visible = visible_rows;
            first_row = std::min(first_row, max_first());
        }

        size_t first() const { return first_row; }
        bool scrollable() const { return total > visible; }

        void scroll(int rows)
        {
            first_row = static_cast<size_t>(std::clamp<long>(
                static_cast<long>(first_row) + rows, 0, static_cast<long>(max_first())));
        }

        // Wheel input: a negative offset scrolls down one row.
        void scroll_wheel(double yoffset) { scroll(yoffset < 0 ? 1 : yoffset > 0 ? -1 : 0); }
        void reset() { first_row = 0; dragging = false; }
        void release() { dragging = false; }

        // Drags the thumb while pressed. True when the cursor is on, or dragging, the bar.
        bool cursor(Point<int16_t> pos, bool down)
        {
            if (!scrollable()) return false;
            const bool over = area.contains(pos);
            if (down && (over || dragging))
            {
                dragging = true;
                const double ratio = std::clamp(
                    static_cast<double>(pos.y() - area.t()) / std::max<int>(1, area.height()), 0.0, 1.0);
                first_row = static_cast<size_t>(std::lround(ratio * max_first()));
                return true;
            }
            const bool was_dragging = dragging;
            dragging = false;
            return over || was_dragging;
        }

        void draw() const
        {
            if (!scrollable()) return;
            const int16_t width = area.width();
            UIStyle::draw_panel(area, width / 2, UIStyle::CELL, UIStyle::PANEL_BORDER);
            const auto thumb_height = std::max<int>(2 * width, static_cast<int>(area.height() * visible / total));
            const auto travel = std::max<int>(0, area.height() - thumb_height);
            const auto top = static_cast<int16_t>(area.t() + static_cast<int>(travel * first_row / max_first()));
            UIStyle::draw_panel({area.l(), area.r(), top, static_cast<int16_t>(top + thumb_height)},
                width / 2, UIStyle::ACCENT, UIStyle::ACCENT);
        }

    private:
        size_t max_first() const { return total > visible ? total - visible : 0; }

        Rectangle<int16_t> area;
        size_t total = 0;
        size_t visible = 0;
        size_t first_row = 0;
        bool dragging = false;
    };
}
