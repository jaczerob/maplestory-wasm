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
#include "../../Graphics/Color.h"
#include "../../Template/Rectangle.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace jrc
{
    // Unified UI palette, radii, and code-drawn shapes backed by generated textures.
    // Tokens and values: docs/mobile-ui/unified-ui.md#design-tokens.
    namespace UIStyle
    {
        // Light full-screen windows.
        inline constexpr Color HEADER{0x415066FFu};
        inline constexpr Color NAV{0x2B3646FFu};
        inline constexpr Color NAV_TEXT{0xAEB6C2FFu};
        inline constexpr Color BODY{0xF2F2F2FFu};
        inline constexpr Color CARD{0xFFFFFFFFu};
        inline constexpr Color WELL{0xEAEAEAFFu};
        inline constexpr Color SECTION{0xDCDCDCFFu};
        inline constexpr Color SLOT{0xDCDEE1FFu};
        inline constexpr Color DIVIDER{0xD5D7DBFFu};
        inline constexpr Color TEXT{0x3A4252FFu};
        inline constexpr Color TEXT_MUTED{0x7A818BFFu};
        inline constexpr Color ORANGE{0xEE7546FFu};
        inline constexpr Color ORANGE_EDGE{0xC95A33FFu};
        inline constexpr Color STEEL{0x4C87B0FFu};
        inline constexpr Color STEEL_EDGE{0x3B6C8FFFu};
        inline constexpr Color SLATE{0x617A95FFu};
        inline constexpr Color DISABLED{0xC3C3C3FFu};
        inline constexpr Color DISABLED_TEXT{0xF2F2F2FFu};
        inline constexpr Color SELECTED{0xF6C944FFu};

        // Frameless HUD over the game.
        inline constexpr Color HUD_FILL{0x1B202AB8u};
        inline constexpr Color HUD_STRONG{0x181D25EBu};
        inline constexpr Color HUD_TILE{0x1F2638FFu};
        inline constexpr Color HUD_BUTTON{0x5B626CD9u};
        inline constexpr Color HUD_TAB{0x3F6FE0FFu};
        inline constexpr Color HP{0xF2542DFFu};
        inline constexpr Color MP{0x0CAEFDFFu};
        inline constexpr Color EXP{0x7AC300FFu};
        inline constexpr Color EXP_TEXT{0xC6F07AFFu};
        inline constexpr Color TRACK{0x00000073u};
        inline constexpr Color BACKDROP{0x00000080u};
        inline constexpr Color PARTY{0x7DB52AFFu};
        inline constexpr Color BADGE{0x342017FFu};
        inline constexpr Color BADGE_EDGE{0xD8B25AFFu};
        // The 1 px offset copy behind HUD text and glyphs.
        inline constexpr Color SHADOW{0x00000099u};

        // Radii: window cards and buttons; slots, chips, and HUD fills; key chips.
        inline constexpr int16_t CARD_RADIUS = 6;
        inline constexpr int16_t SLOT_RADIUS = 4;
        inline constexpr int16_t KEY_RADIUS = 3;

        // color moved toward white (amount > 0) or black (amount < 0) by |amount| (0..1); alpha kept.
        Color shade(const Color& color, float amount);

        // Rounded rectangle; a radius of half the height gives a pill.
        void draw_rounded(const Rectangle<int16_t>& bounds, int16_t radius, const Color& color);
        // Inner outline of a rounded rectangle, thickness pixels wide.
        void draw_outline(const Rectangle<int16_t>& bounds, int16_t radius, int16_t thickness, const Color& color);
        // Circle centered in bounds.
        void draw_circle(const Rectangle<int16_t>& bounds, const Color& color);
        void draw_ring(const Rectangle<int16_t>& bounds, int16_t thickness, const Color& color);
        // Clockwise sweep from twelve o'clock covering fraction (0..1) of the circle.
        void draw_cooldown(const Rectangle<int16_t>& bounds, float fraction, const Color& color);
        // TRACK bar with fill covering fraction (0..1) of its width.
        void draw_bar(const Rectangle<int16_t>& bounds, int16_t radius, float fraction, const Color& fill);
        // color across bounds, fading to transparent over the left and right percent (0..100) of the width.
        void draw_fade(const Rectangle<int16_t>& bounds, const Color& color, int left, int right);
        // Soft ellipse filling bounds: color at the centre, clear at the rim, such as a shadow at a character's feet.
        void draw_shadow(const Rectangle<int16_t>& bounds, const Color& color);

        // Anti-aliased coverage masks (one byte per pixel) behind the drawn shapes.
        std::vector<uint8_t> rounded_mask(int16_t width, int16_t height, int16_t radius, int16_t border);
        std::vector<uint8_t> ring_mask(int16_t diameter, int16_t thickness);
        std::vector<uint8_t> sweep_mask(int16_t diameter, float fraction);
        std::vector<uint8_t> fade_mask(int16_t width, int16_t height, int left, int right);
        // Supersampled coverage of the pixel-space points where inside(x, y) holds.
        std::vector<uint8_t> coverage_mask(int16_t width, int16_t height,
            const std::function<bool(double, double)>& inside);
        // Draws make()'s RGBA pixels (bounds' size), generated once per key and size, then cached.
        void draw_generated(int key, const Rectangle<int16_t>& bounds, const Color& color,
            const std::function<std::vector<uint8_t>()>& make);
    }
}
