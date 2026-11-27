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
#include "UIIcons.h"

#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

// Small window controls from docs/mobile-ui/unified-ui.md#components. Rectangles are in screen UI pixels.
namespace jrc
{
    // NAV track with equal segments; the selected one is ORANGE with a white label.
    class SegmentedControl
    {
    public:
        explicit SegmentedControl(const std::vector<std::string>& labels);

        void set_area(const Rectangle<int16_t>& area);
        size_t selected() const { return selection; }
        // Out-of-range indices are ignored.
        void select(size_t index);
        // Segment under pos, or -1.
        int segment_at(Point<int16_t> pos) const;
        Rectangle<int16_t> segment_bounds(size_t index) const;
        void draw() const;

    private:
        std::vector<Text> labels;
        Rectangle<int16_t> area;
        size_t selection = 0;
    };

    // [-10] [-] [value] [+] [+10] [Max] quantity stepper; the value stays within its range.
    class Stepper
    {
    public:
        enum Control { MINUS_TEN, MINUS, PLUS, PLUS_TEN, MAX, NUM_CONTROLS };

        Stepper();

        // An inverted range collapses to min.
        void set_range(int32_t min, int32_t max);
        void set_value(int32_t value);
        int32_t value() const { return current; }
        void press(Control control);
        // Applies the control under pos; false when pos misses every control.
        bool press_at(Point<int16_t> pos);

        void set_area(const Rectangle<int16_t>& area);
        Rectangle<int16_t> control_bounds(Control control) const;
        Rectangle<int16_t> value_bounds() const;
        void draw() const;

    private:
        std::array<Text, NUM_CONTROLS> labels;
        Text number;
        Rectangle<int16_t> area;
        int32_t minimum = 0;
        int32_t maximum = 0;
        int32_t current = 0;
    };

    // SECTION band with its label at the left inset.
    void draw_section(const Rectangle<int16_t>& band, const Text& label);
    // CARD with a soft steel tint peaking mid-height, behind a character preview.
    void draw_backdrop(const Rectangle<int16_t>& area);
    // SLOT square with the icon centred, a shadowed count at the bottom right, and an ORANGE inset when selected.
    void draw_slot(const Rectangle<int16_t>& slot, const Texture& icon, const Text& count, bool selected);
    // STEEL inset over a hovered slot.
    void draw_hover(const Rectangle<int16_t>& slot);
    // Value chip width for label with an optional leading glyph.
    int16_t chip_width(const Text& label, bool glyph);
    // Value chip; on_header uses the translucent header fill and white text.
    void draw_chip(const Rectangle<int16_t>& chip, const Text& label, std::optional<UIIcons::Glyph> glyph = {},
        bool on_header = false);
    // Key chip on a cell's top-right (or top-left) corner, overhanging it by 3 and at most the cell's width.
    Rectangle<int16_t> key_chip_bounds(const Rectangle<int16_t>& cell, const Text& label, bool left = false);
    void draw_key_chip(const Rectangle<int16_t>& cell, const Text& label, bool left = false);
}
