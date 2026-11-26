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

#include "../../Graphics/Text.h"
#include "../../Template/Rectangle.h"

#include <string>

namespace jrc
{
    // Shorten a single-line label in place with "..." to fit max_width; clears it when nothing fits.
    inline void fit_text(Text& label, int16_t max_width)
    {
        if (label.width() <= max_width) return;
        std::string text = label.get_text();
        while (!text.empty())
        {
            size_t cut = text.size() - 1;
            while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80)
                --cut;
            text.erase(cut);
            label.change_text(text + "...");
            if (label.width() <= max_width) return;
        }
        label.change_text("");
    }

    // Draw y that centres a font's glyph box vertically in [top, top + height).
    inline int16_t centred_top(const Text::Metrics& font, int16_t top, int16_t height)
    {
        const int spare = height - font.ascent - font.descent;
        return static_cast<int16_t>(top + (spare >= 0 ? spare / 2 : (spare - 1) / 2) + font.ascent - font.baseline);
    }

    // Draw position for single-line text centred vertically in rect and aligned left, centre, or right.
    inline Point<int16_t> text_position(const Text& text, const Rectangle<int16_t>& rect, Text::Alignment align)
    {
        const int width = text.width();
        const int left = align == Text::LEFT ? rect.l() : align == Text::CENTER ?
            rect.l() + (rect.width() - width) / 2 : rect.r() - width;
        const int anchor = text.get_alignment() == Text::LEFT ? 0 : text.get_alignment() == Text::CENTER ?
            width / 2 : width;
        return {static_cast<int16_t>(left + anchor), centred_top(text.metrics(), rect.t(), rect.height())};
    }

    // Draws text at pos tinted by tint (white text takes the tint's colour) over a 1 px dark shadow
    // offset down and right, for text over the game.
    inline void draw_shadowed(const Text& text, Point<int16_t> pos, const Color& tint = Color::WHITE)
    {
        text.draw(DrawArgument(pos + Point<int16_t>(1, 1), UIStyle::SHADOW));
        text.draw(DrawArgument(pos, tint));
    }

    // Draws single-line text centred in rect on its glyph box, tinted; shadow is for HUD text.
    inline void draw_text_in(const Text& text, const Rectangle<int16_t>& rect, Text::Alignment align,
        const Color& tint = Color::WHITE, bool shadow = false)
    {
        const auto pos = text_position(text, rect, align);
        if (shadow) draw_shadowed(text, pos, tint);
        else text.draw(DrawArgument(pos, tint));
    }
}
