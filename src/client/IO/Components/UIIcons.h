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
    // Code-drawn white glyphs; HUD callers add a 1 px shadow.
    namespace UIIcons
    {
        enum class Glyph : uint8_t
        {
            SWORD, JUMP, PICKUP, TALK, CHEVRON_LEFT, CHEVRON_RIGHT,
            CHARACTER, INVENTORY, EQUIPMENT, SKILLS, QUESTS, WORLD_MAP, PARTY, KEY_CONFIG,
            QUICK_SLOTS, OPTIONS, CASH_SHOP, TRADE, QUIT, MENU, PLUS, MINUS, CLOSE,
            LOCK, CHEVRON_UP, CHEVRON_DOWN, FACE, SIT, CROWN, SORT,
            // Item types: empty equipment slots and Bag tabs.
            CAP, GLASSES, EARRING, PANTS, SHOES, GLOVE, CAPE, SHIELD, RING, PENDANT, MEDAL, BELT, POTION, BOX,
            // The touch page button.
            SWAP,
            // Checkbox mark.
            CHECK,
            // Character creation's gender toggle.
            MALE, FEMALE,
            // The Menu's channel selector, buddy list, guild, monster book, mailbox and family.
            CHANNEL, BUDDY, GUILD, BOOK, MAIL, FAMILY,
            COUNT
        };

        // Default share of a button's shorter side the glyph square takes.
        inline constexpr int PERCENT = 60;

        // Anti-aliased coverage of glyph in a size x size square, one byte per pixel.
        std::vector<uint8_t> glyph_mask(Glyph glyph, int16_t size);
        // RGBA pixels: white with the glyph's coverage as alpha.
        std::vector<uint8_t> glyph_rgba(Glyph glyph, int16_t size);
        // Square of size (at most the shorter side) centered in bounds.
        Rectangle<int16_t> centered_square(const Rectangle<int16_t>& bounds, int16_t size);
        // Square of percent of bounds' shorter side, centered in bounds.
        Rectangle<int16_t> glyph_bounds(const Rectangle<int16_t>& bounds, int percent = PERCENT);
        // Draws glyph filling square, tinted by color, over a 1 px SHADOW copy when shadow is set.
        void draw_glyph_in(Glyph glyph, const Rectangle<int16_t>& square, const Color& color = Color::WHITE,
            bool shadow = false);
        // Draws glyph in glyph_bounds(bounds); the texture is cached per glyph and size.
        void draw_glyph(Glyph glyph, const Rectangle<int16_t>& bounds, const Color& color = Color::WHITE,
            bool shadow = false);
    }

    // Bare HUD glyph with a shadow; hover and press show a HUD_FILL circle. The whole area is the target.
    class GlyphButton : public Button
    {
    public:
        explicit GlyphButton(UIIcons::Glyph glyph);

        void draw(Point<int16_t> parentpos) const override;
        Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;
        // Circle area relative to the parent, inactive when empty; a glyph_size of 0 keeps the default share.
        void place(const Rectangle<int16_t>& area, int16_t glyph_size = 0);

    private:
        UIIcons::Glyph glyph;
        Rectangle<int16_t> area;
        int16_t glyph_size = 0;
    };
}
