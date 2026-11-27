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

#include <algorithm>
#include <cmath>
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

    // Largest scale at which single-line text's glyph box fits rect; 0 when either is empty.
    inline float text_fit_scale(const Text& text, const Rectangle<int16_t>& rect)
    {
        const auto font = text.metrics();
        const int width = text.width(), height = font.ascent + font.descent;
        if (width <= 0 || height <= 0 || rect.empty()) return 0;
        return std::min(rect.width() / static_cast<float>(width), rect.height() / static_cast<float>(height));
    }

    // Draws single-line text at scale (by default, the scale that fills rect) on its glyph box, centred vertically
    // in rect and aligned left, centre, or right, tinted. For lettering that grows or shrinks with a graphic, and
    // for the typography roles.
    inline void draw_text_scaled_in(const Text& text, const Rectangle<int16_t>& rect, const Color& tint = Color::WHITE,
        float scale = 0, Text::Alignment align = Text::CENTER)
    {
        if (scale <= 0) scale = text_fit_scale(text, rect);
        if (scale <= 0) return;
        const auto font = text.metrics();
        const int width = text.width(), height = font.ascent + font.descent;
        const float anchor = text.get_alignment() == Text::LEFT ? 0.0f : text.get_alignment() == Text::CENTER ?
            width / 2.0f : static_cast<float>(width);
        const float spare = rect.width() - width * scale;
        const float left = rect.l() + (align == Text::LEFT ? 0.0f : align == Text::CENTER ? spare / 2 : spare);
        const Point<int16_t> pos(static_cast<int16_t>(std::lround(left + anchor * scale)),
            static_cast<int16_t>(std::lround(rect.t() + (rect.height() - height * scale) / 2 + (font.ascent - font.baseline) * scale)));
        text.draw(DrawArgument(pos, pos, {}, scale, scale, tint, 0.0f));
    }
}
