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
#include "Button.h"
#include "UIStyle.h"

#include <cstdint>
#include <vector>

namespace jrc
{
    // Code-drawn cream glyphs with a soft shadow for round UIStyle buttons.
    namespace UIIcons
    {
        enum class Glyph : uint8_t
        {
            SWORD, JUMP, PICKUP, TALK, CHEVRON_LEFT, CHEVRON_RIGHT,
            CHARACTER, INVENTORY, EQUIPMENT, SKILLS, QUESTS, WORLD_MAP, PARTY, KEY_CONFIG,
            QUICK_SLOTS, OPTIONS, CASH_SHOP, TRADE, QUIT, MENU, PLUS, MINUS, CLOSE,
            COUNT
        };

        // Share of a button's shorter side the glyph square takes.
        inline constexpr int PERCENT = 60;

        // Anti-aliased coverage of glyph in a size x size square, one byte per pixel.
        std::vector<uint8_t> glyph_mask(Glyph glyph, int16_t size);
        // RGBA pixels: the glyph in white over a dark offset shadow.
        std::vector<uint8_t> glyph_rgba(Glyph glyph, int16_t size);
        // Square of PERCENT of bounds' shorter side, centered in bounds.
        Rectangle<int16_t> glyph_bounds(const Rectangle<int16_t>& bounds);
        // Draws glyph in glyph_bounds(bounds), tinted by color; the texture is cached per size.
        void draw_glyph(Glyph glyph, const Rectangle<int16_t>& bounds, const Color& color = UIStyle::GLYPH);
    }

    // Round button with a glyph; the whole circle is the target.
    class GlyphButton : public Button
    {
    public:
        explicit GlyphButton(UIIcons::Glyph glyph);

        void draw(Point<int16_t> parentpos) const override;
        Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;
        // Circle area relative to the parent; inactive when empty.
        void place(const Rectangle<int16_t>& area);

    private:
        UIIcons::Glyph glyph;
        Rectangle<int16_t> area;
    };
}
