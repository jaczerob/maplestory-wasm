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
#include "UIStyle.h"

#include "../../Graphics/DrawBounds.h"
#include "../../Graphics/RgbaTexture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace jrc
{
    namespace
    {
        constexpr int SAMPLES = 4;
        constexpr int SWEEP_STEPS = 64;
        constexpr size_t MAX_CACHED = 256;
        constexpr double TURN = 6.28318530717958647692;

        enum Shape { FILL, OUTLINE, RING, SWEEP, CUSTOM };

        struct Generated
        {
            size_t id;
            int16_t width;
            int16_t height;
            std::vector<uint8_t> rgba;
        };

        // Fraction of SAMPLES x SAMPLES points per pixel inside the shape.
        template <typename Inside>
        std::vector<uint8_t> coverage(int16_t width, int16_t height, Inside inside)
        {
            std::vector<uint8_t> mask(static_cast<size_t>(std::max<int16_t>(width, 0)) * std::max<int16_t>(height, 0));
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    int hits = 0;
                    for (int sy = 0; sy < SAMPLES; ++sy)
                        for (int sx = 0; sx < SAMPLES; ++sx)
                            hits += inside(x + (sx + 0.5) / SAMPLES, y + (sy + 0.5) / SAMPLES);
                    mask[static_cast<size_t>(y) * width + x] = static_cast<uint8_t>(hits * 255 / (SAMPLES * SAMPLES));
                }
            return mask;
        }

        bool in_rounded(double x, double y, double width, double height, double radius)
        {
            const double dx = std::max({radius - x, x - (width - radius), 0.0});
            const double dy = std::max({radius - y, y - (height - radius), 0.0});
            return x >= 0 && y >= 0 && x <= width && y <= height && dx * dx + dy * dy <= radius * radius;
        }

        // Texture for key, built by make on first use. The cache resets when full.
        const Generated& cached(const std::array<int, 5>& key, const std::function<std::vector<uint8_t>()>& make)
        {
            static std::map<std::array<int, 5>, Generated> cache;
            static size_t next_id = 1;
            if (auto found = cache.find(key); found != cache.end()) return found->second;
            if (cache.size() >= MAX_CACHED) cache.clear();
            return cache.emplace(key, Generated{next_id++, static_cast<int16_t>(key[1]),
                static_cast<int16_t>(key[2]), make()}).first->second;
        }

        const Generated& generated(Shape shape, int16_t width, int16_t height, int a, int b)
        {
            return cached({shape, width, height, a, b}, [=]() {
                std::vector<uint8_t> mask;
                switch (shape)
                {
                case FILL:
                case OUTLINE:
                    mask = UIStyle::rounded_mask(width, height, static_cast<int16_t>(a), static_cast<int16_t>(b));
                    break;
                case RING:
                    mask = UIStyle::ring_mask(width, static_cast<int16_t>(a));
                    break;
                case SWEEP:
                    mask = UIStyle::sweep_mask(width, static_cast<float>(a) / SWEEP_STEPS);
                    break;
                default:
                    break;
                }
                std::vector<uint8_t> rgba(mask.size() * 4, 255);
                for (size_t i = 0; i < mask.size(); ++i) rgba[i * 4 + 3] = mask[i];
                return rgba;
            });
        }

        void draw(const Generated& texture, const Rectangle<int16_t>& bounds, const Color& color)
        {
            if (texture.rgba.empty() || color.invisible()) return;
            DrawBounds::check(bounds, DrawBounds::Kind::RECTANGLE);
            draw_rgba(texture.id, texture.width, texture.height, texture.rgba.data(), bounds, color);
        }

        // Square of the largest circle centered in bounds.
        Rectangle<int16_t> circle_bounds(const Rectangle<int16_t>& bounds)
        {
            const int16_t size = std::min(bounds.width(), bounds.height());
            const auto left = static_cast<int16_t>(bounds.l() + (bounds.width() - size) / 2);
            const auto top = static_cast<int16_t>(bounds.t() + (bounds.height() - size) / 2);
            return {left, static_cast<int16_t>(left + size), top, static_cast<int16_t>(top + size)};
        }
    }

    std::vector<uint8_t> UIStyle::rounded_mask(int16_t width, int16_t height, int16_t radius, int16_t border)
    {
        const double r = std::clamp<double>(radius, 0, std::min(width, height) / 2.0);
        return coverage(width, height, [=](double x, double y) {
            if (!in_rounded(x, y, width, height, r)) return false;
            return border <= 0 || !in_rounded(x - border, y - border, width - 2.0 * border,
                height - 2.0 * border, std::max(0.0, r - border));
        });
    }

    std::vector<uint8_t> UIStyle::coverage_mask(int16_t width, int16_t height,
        const std::function<bool(double, double)>& inside)
    {
        return coverage(width, height, inside);
    }

    void UIStyle::draw_generated(int key, const Rectangle<int16_t>& bounds, const Color& color,
        const std::function<std::vector<uint8_t>()>& make)
    {
        if (bounds.width() <= 0 || bounds.height() <= 0 || color.invisible()) return;
        draw(cached({CUSTOM, bounds.width(), bounds.height(), key, 0}, make), bounds, color);
    }

    std::vector<uint8_t> UIStyle::ring_mask(int16_t diameter, int16_t thickness)
    {
        const double radius = diameter / 2.0;
        return coverage(diameter, diameter, [=](double x, double y) {
            const double distance = std::hypot(x - radius, y - radius);
            return distance <= radius && distance >= radius - thickness;
        });
    }

    std::vector<uint8_t> UIStyle::sweep_mask(int16_t diameter, float fraction)
    {
        const double radius = diameter / 2.0;
        const double sweep = std::clamp(fraction, 0.0f, 1.0f) * TURN;
        return coverage(diameter, diameter, [=](double x, double y) {
            if (std::hypot(x - radius, y - radius) > radius) return false;
            double angle = std::atan2(x - radius, radius - y);
            if (angle < 0) angle += TURN;
            return angle <= sweep;
        });
    }

    void UIStyle::draw_panel(const Rectangle<int16_t>& bounds, int16_t radius, const Color& fill, const Color& border)
    {
        if (bounds.width() <= 0 || bounds.height() <= 0) return;
        draw(generated(FILL, bounds.width(), bounds.height(), radius, 0), bounds, fill);
        draw(generated(OUTLINE, bounds.width(), bounds.height(), radius, BORDER), bounds, border);
    }

    void UIStyle::draw_circle(const Rectangle<int16_t>& bounds, const Color& color)
    {
        const auto square = circle_bounds(bounds);
        if (square.width() <= 0) return;
        draw(generated(RING, square.width(), square.width(), square.width(), 0), square, color);
    }

    void UIStyle::draw_ring(const Rectangle<int16_t>& bounds, int16_t thickness, const Color& color)
    {
        const auto square = circle_bounds(bounds);
        if (square.width() <= 0 || thickness <= 0) return;
        draw(generated(RING, square.width(), square.width(), thickness, 0), square, color);
    }

    void UIStyle::draw_cooldown(const Rectangle<int16_t>& bounds, float fraction, const Color& color)
    {
        const auto square = circle_bounds(bounds);
        const int steps = static_cast<int>(std::lround(std::clamp(fraction, 0.0f, 1.0f) * SWEEP_STEPS));
        if (square.width() <= 0 || steps == 0) return;
        draw(generated(SWEEP, square.width(), square.width(), steps, 0), square, color);
    }
}

// --- Top HUD helpers (slice 2) ---
namespace jrc
{
    void UIStyle::draw_bar(const Rectangle<int16_t>& bounds, float fraction, const Color& fill)
    {
        if (bounds.width() <= 0 || bounds.height() <= 0) return;
        const auto radius = static_cast<int16_t>(bounds.height() / 2);
        draw_panel(bounds, radius, BAR_TRACK, BAR_BORDER);
        const auto inner = static_cast<int16_t>(bounds.width() - 2 * BORDER);
        const auto width = static_cast<int16_t>(std::lround(std::clamp(fraction, 0.0f, 1.0f) * inner));
        if (width <= 0 || bounds.height() <= 2 * BORDER) return;
        const Rectangle<int16_t> filled{static_cast<int16_t>(bounds.l() + BORDER),
            static_cast<int16_t>(bounds.l() + BORDER + width), static_cast<int16_t>(bounds.t() + BORDER),
            static_cast<int16_t>(bounds.b() - BORDER)};
        draw_panel(filled, static_cast<int16_t>(radius - BORDER), fill, Color());
    }
}
