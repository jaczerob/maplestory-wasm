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
    namespace UIStyle
    {
        // Translucent navy panels with gold borders and cyan accents.
        inline constexpr Color PANEL{0x14233CD9u};
        inline constexpr Color PANEL_BORDER{0xD8B25AFFu};
        inline constexpr Color CELL{0x0B1628CCu};
        inline constexpr Color ACCENT{0x4FD6F0FFu};
        inline constexpr Color TEXT{0xFFFFFFFFu};
        inline constexpr Color TEXT_MUTED{0xB8C2D0FFu};
        inline constexpr Color COOLDOWN{0x000000A6u};
        inline constexpr Color GLYPH{0xFFF6E2FFu};

        inline constexpr int16_t PANEL_RADIUS = 8;
        inline constexpr int16_t CELL_RADIUS = 6;
        inline constexpr int16_t BORDER = 1;

        // Rounded rectangle filled with fill and outlined with border.
        void draw_panel(const Rectangle<int16_t>& bounds, int16_t radius, const Color& fill, const Color& border);
        // Circle centered in bounds.
        void draw_circle(const Rectangle<int16_t>& bounds, const Color& color);
        void draw_ring(const Rectangle<int16_t>& bounds, int16_t thickness, const Color& color);
        // Clockwise sweep from twelve o'clock covering fraction (0..1) of the circle.
        void draw_cooldown(const Rectangle<int16_t>& bounds, float fraction, const Color& color);

        // --- Top HUD helpers (slice 2) ---
        inline constexpr Color BAR_TRACK{0x050B16D9u};
        inline constexpr Color BAR_BORDER{0x4A5C7AFFu};
        inline constexpr Color HP_FILL{0xE04A4AFFu};
        inline constexpr Color MP_FILL{0x3C8CF0FFu};
        inline constexpr Color EXP_FILL{0xF0C040FFu};
        inline constexpr Color BUTTON_HOVER{0x2A4A78E6u};
        inline constexpr Color BUTTON_PRESSED{0x07101EF2u};

        // Pill-shaped bar: dark track with a fill covering fraction (0..1) of its width.
        void draw_bar(const Rectangle<int16_t>& bounds, float fraction, const Color& fill);

        // Anti-aliased coverage masks (one byte per pixel) behind the drawn shapes.
        std::vector<uint8_t> rounded_mask(int16_t width, int16_t height, int16_t radius, int16_t border);
        std::vector<uint8_t> ring_mask(int16_t diameter, int16_t thickness);
        std::vector<uint8_t> sweep_mask(int16_t diameter, float fraction);
        // Supersampled coverage of the pixel-space points where inside(x, y) holds.
        std::vector<uint8_t> coverage_mask(int16_t width, int16_t height,
            const std::function<bool(double, double)>& inside);
        // Draws make()'s RGBA pixels (bounds' size), generated once per key and size, then cached.
        void draw_generated(int key, const Rectangle<int16_t>& bounds, const Color& color,
            const std::function<std::vector<uint8_t>()>& make);
    }
}
