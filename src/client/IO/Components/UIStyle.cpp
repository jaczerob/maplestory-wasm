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

        enum Shape { CORNER, OUTLINE, RING, SWEEP, FADE, CUSTOM };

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

        // Quarter disc of radius r for corner k (bit 0: right, bit 1: bottom) of a rounded rectangle.
        std::vector<uint8_t> corner_mask(int16_t r, int k)
        {
            const double cx = k & 1 ? 0 : r, cy = k & 2 ? 0 : r;
            return coverage(r, r, [=](double x, double y) { return std::hypot(x - cx, y - cy) <= r; });
        }

        void solid(int l, int r, int t, int b, const Color& color)
        {
            if (r <= l || b <= t) return;
            const Rectangle<int16_t> bounds(static_cast<int16_t>(l), static_cast<int16_t>(r),
                static_cast<int16_t>(t), static_cast<int16_t>(b));
            DrawBounds::check(bounds, DrawBounds::Kind::RECTANGLE);
            draw_solid(bounds, color);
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
                case CORNER:
                    mask = corner_mask(width, a);
                    break;
                case OUTLINE:
                    mask = UIStyle::rounded_mask(width, height, static_cast<int16_t>(a), static_cast<int16_t>(b));
                    break;
                case RING:
                    mask = UIStyle::ring_mask(width, static_cast<int16_t>(a));
                    break;
                case SWEEP:
                    mask = UIStyle::sweep_mask(width, static_cast<float>(a) / SWEEP_STEPS);
                    break;
                case FADE:
                    mask = UIStyle::fade_mask(width, height, a, b);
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

    void UIStyle::draw_shadow(const Rectangle<int16_t>& bounds, const Color& color)
    {
        constexpr int SHADOW_KEY = 0x53484457;
        const int16_t w = bounds.width(), h = bounds.height();
        draw_generated(SHADOW_KEY, bounds, color, [w, h]() {
            std::vector<uint8_t> rgba(static_cast<size_t>(w) * h * 4, 255);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const double dx = (x + 0.5 - w / 2.0) / (w / 2.0), dy = (y + 0.5 - h / 2.0) / (h / 2.0);
                    rgba[(static_cast<size_t>(y) * w + x) * 4 + 3] =
                        static_cast<uint8_t>(255 * std::max(0.0, 1 - std::hypot(dx, dy)));
                }
            return rgba;
        });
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

    std::vector<uint8_t> UIStyle::fade_mask(int16_t width, int16_t height, int left, int right)
    {
        std::vector<uint8_t> mask(static_cast<size_t>(std::max<int16_t>(width, 0)) * std::max<int16_t>(height, 0));
        for (size_t i = 0; i < mask.size(); ++i)
        {
            const double t = (i % width + 0.5) * 100 / width;
            const double alpha = std::min({1.0, left > 0 ? t / left : 1.0, right > 0 ? (100 - t) / right : 1.0});
            mask[i] = static_cast<uint8_t>(std::lround(std::max(alpha, 0.0) * 255));
        }
        return mask;
    }

    Color UIStyle::shade(const Color& color, float amount)
    {
        const float target = amount > 0 ? 1.0f : 0.0f, t = std::min(std::abs(amount), 1.0f);
        const auto mix = [=](float value) { return value + (target - value) * t; };
        return {mix(color.r()), mix(color.g()), mix(color.b()), color.a()};
    }

    void UIStyle::draw_rounded(const Rectangle<int16_t>& bounds, int16_t radius, const Color& color)
    {
        const int width = bounds.width(), height = bounds.height();
        if (width <= 0 || height <= 0 || color.invisible()) return;
        // Solid middle and side strips plus four cached corner textures, so size costs nothing.
        const auto r = static_cast<int16_t>(std::clamp<int>(radius, 0, std::min(width, height) / 2));
        const int l = bounds.l(), right = bounds.r(), t = bounds.t(), b = bounds.b();
        solid(l + r, right - r, t, b, color);
        if (r == 0) return;
        solid(l, l + r, t + r, b - r, color);
        solid(right - r, right, t + r, b - r, color);
        for (int k = 0; k < 4; ++k)
        {
            const auto x = static_cast<int16_t>(k & 1 ? right - r : l), y = static_cast<int16_t>(k & 2 ? b - r : t);
            draw(generated(CORNER, r, r, k, 0), {x, static_cast<int16_t>(x + r), y, static_cast<int16_t>(y + r)}, color);
        }
    }

    void UIStyle::draw_outline(const Rectangle<int16_t>& bounds, int16_t radius, int16_t thickness, const Color& color)
    {
        if (bounds.width() <= 0 || bounds.height() <= 0 || thickness <= 0) return;
        draw(generated(OUTLINE, bounds.width(), bounds.height(), radius, thickness), bounds, color);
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

    void UIStyle::draw_fade(const Rectangle<int16_t>& bounds, const Color& color, int left, int right)
    {
        if (bounds.width() <= 0 || bounds.height() <= 0) return;
        draw(generated(FADE, bounds.width(), bounds.height(), std::clamp(left, 0, 100), std::clamp(right, 0, 100)),
            bounds, color);
    }

    void UIStyle::draw_bar(const Rectangle<int16_t>& bounds, int16_t radius, float fraction, const Color& fill)
    {
        draw_rounded(bounds, radius, TRACK);
        const auto width = static_cast<int16_t>(std::lround(std::clamp(fraction, 0.0f, 1.0f) * bounds.width()));
        if (width > 0)
            draw_rounded({bounds.l(), static_cast<int16_t>(bounds.l() + width), bounds.t(), bounds.b()}, radius, fill);
    }
}
