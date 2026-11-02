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
#include "Color.h"

#include "../Template/Rectangle.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace jrc
{
    class DrawArgument
    {
    public:
        constexpr DrawArgument()
            : DrawArgument(0, 0) {}

        constexpr DrawArgument(int16_t x, int16_t y)
            : DrawArgument(Point<int16_t>{x, y}) {}

        constexpr DrawArgument(Point<int16_t> p)
            : DrawArgument(p, 1.0f) {}

        constexpr DrawArgument(Point<int16_t> p, float xs, float ys)
            : DrawArgument(p, p, xs, ys, 1.0f) {}

        constexpr DrawArgument(Point<int16_t> p, Point<int16_t> s)
            : DrawArgument(p, p, s, 1.0f, 1.0f, 1.0f, 0.0f) {}

        constexpr DrawArgument(Point<int16_t> p, bool flip)
            : DrawArgument(p, flip, 1.0f) {}

        constexpr DrawArgument(float ang, Point<int16_t> p, float opc)
            : DrawArgument(ang, p, false, opc) {}

        constexpr DrawArgument(Point<int16_t> p, float opc)
            : DrawArgument(p, false, opc) {}

        constexpr DrawArgument(Point<int16_t> p, Color color)
            : DrawArgument(p, p, {}, 1.0f, 1.0f, color, 0.0f) {}

        constexpr DrawArgument(Point<int16_t> p, bool flip, Point<int16_t> c)
            : DrawArgument(p, c, flip ? -1.0f : 1.0f, 1.0f, 1.0f) {}

        constexpr DrawArgument(Point<int16_t> p, Point<int16_t> c,
            float xs, float ys, float opc)
            : DrawArgument(p, c, {}, xs, ys, opc, 0.0f) {}

        constexpr DrawArgument(bool flip)
            : DrawArgument(flip ? -1.0f : 1.0f, 1.0f, 1.0f) {}

        constexpr DrawArgument(float xs, float ys, float opc)
            : DrawArgument({}, xs, ys, opc) {}

        constexpr DrawArgument(Point<int16_t> p, float xs, float ys, float opc)
            : DrawArgument(p, p, xs, ys, opc) {}

        constexpr DrawArgument(Point<int16_t> p, bool flip, float opc)
            : DrawArgument(p, p, flip ? -1.0f : 1.0f, 1.0f, opc) {}

        constexpr DrawArgument(float ang, Point<int16_t> p, bool flip, float opc)
            : DrawArgument(p, p, {}, flip ? -1.0f : 1.0f, 1.0f, opc, ang) {}

        constexpr DrawArgument(Point<int16_t> p, Point<int16_t> c,
            Point<int16_t> s, float xs, float ys, float opc, float ang,
            Rectangle<int16_t> clip = {}, bool has_clip = false)
            : pos(p), center(c), stretch(s), xscale(xs), yscale(ys), angle(ang), color(1.0f, 1.0f, 1.0f, opc),
              clip_rect(clip), clipped(has_clip) {}

        constexpr DrawArgument(Point<int16_t> p, Point<int16_t> c,
            Point<int16_t> s, float xs, float ys, Color color, float ang,
            Rectangle<int16_t> clip = {}, bool has_clip = false)
            : pos(p), center(c), stretch(s), xscale(xs), yscale(ys), angle(ang), color(color),
              clip_rect(clip), clipped(has_clip) {}

        constexpr Point<int16_t> getpos() const
        {
            return pos;
        }

        constexpr Point<int16_t> getstretch() const
        {
            return stretch;
        }

        constexpr float get_xscale() const
        {
            return xscale;
        }

        constexpr float get_yscale() const
        {
            return yscale;
        }

        constexpr const Color& get_color() const
        {
            return color;
        }

        constexpr float get_angle() const
        {
            return angle;
        }

        constexpr bool has_clip() const { return clipped; }
        constexpr Rectangle<int16_t> get_clip() const { return clip_rect; }

        constexpr DrawArgument with_clip(Rectangle<int16_t> clip) const
        {
            if (clipped)
                clip = intersect(clip_rect, clip);
            return {pos, center, stretch, xscale, yscale, color, angle, clip, true};
        }

        constexpr DrawArgument operator + (Point<int16_t> argpos) const
        {
            return {
                pos + argpos,
                center + argpos,
                stretch, xscale, yscale, color, angle, clip_rect, clipped
            };
        }

        constexpr DrawArgument operator + (float argopc) const
        {
            return {
                pos, center, stretch, xscale, yscale,
                color.a() * argopc,
                angle, clip_rect, clipped
            };
        }

        constexpr DrawArgument operator + (const DrawArgument& o) const
        {
            return {
                pos + o.pos,
                center + o.center,
                stretch + o.stretch,
                xscale * o.xscale,
                yscale * o.yscale,
                color * o.color,
                angle + o.angle, merged_clip(o), clipped || o.clipped
            };
        }

        constexpr DrawArgument operator - (const DrawArgument& o) const
        {
            return {
                pos - o.pos,
                center - o.center,
                stretch - o.stretch,
                xscale / o.xscale,
                yscale / o.yscale,
                color / o.color,
                angle - o.angle, merged_clip(o), clipped || o.clipped
            };
        }

        Rectangle<int16_t> get_rectangle(Point<int16_t> origin, Point<int16_t> dimensions) const
        {
            int16_t w = stretch.x();
            if (w == 0)
                w = dimensions.x();

            int16_t h = stretch.y();
            if (h == 0)
                h = dimensions.y();

            Point<int16_t> rlt = pos - center - origin;
            int16_t rl = rlt.x();
            int16_t rr = rlt.x() + w;
            int16_t rt = rlt.y();
            int16_t rb = rlt.y() + h;
            int16_t cx = center.x();
            int16_t cy = center.y();

            return {
                cx + static_cast<int16_t>(xscale * rl),
                cx + static_cast<int16_t>(xscale * rr),
                cy + static_cast<int16_t>(yscale * rt),
                cy + static_cast<int16_t>(yscale * rb)
            };
        }

    private:
        constexpr static Rectangle<int16_t> intersect(Rectangle<int16_t> a, Rectangle<int16_t> b)
        {
            return {
                std::max(a.l(), b.l()), std::min(a.r(), b.r()),
                std::max(a.t(), b.t()), std::min(a.b(), b.b())
            };
        }

        constexpr Rectangle<int16_t> merged_clip(const DrawArgument& other) const
        {
            return clipped ? (other.clipped ? intersect(clip_rect, other.clip_rect) : clip_rect) : other.clip_rect;
        }

        Point<int16_t> pos;
        Point<int16_t> center;
        Point<int16_t> stretch;
        float xscale;
        float yscale;
        float angle;
        Color color;
        Rectangle<int16_t> clip_rect{};
        bool clipped = false;
    };

    struct ClippedTextureRegion
    {
        Rectangle<int16_t> destination;
        Rectangle<int16_t> source;
        bool visible = false;
    };

    inline ClippedTextureRegion clip_texture_region(Rectangle<int16_t> rectangle,
        Point<int16_t> dimensions, Rectangle<int16_t> clip)
    {
        const int32_t x0 = std::max<int32_t>(std::min(rectangle.l(), rectangle.r()), clip.l());
        const int32_t x1 = std::min<int32_t>(std::max(rectangle.l(), rectangle.r()), clip.r());
        const int32_t y0 = std::max<int32_t>(std::min(rectangle.t(), rectangle.b()), clip.t());
        const int32_t y1 = std::min<int32_t>(std::max(rectangle.t(), rectangle.b()), clip.b());
        const int32_t width = std::abs(static_cast<int32_t>(rectangle.r()) - rectangle.l());
        const int32_t height = std::abs(static_cast<int32_t>(rectangle.b()) - rectangle.t());
        if (x0 >= x1 || y0 >= y1 || width == 0 || height == 0 || dimensions.x() <= 0 || dimensions.y() <= 0)
            return {};

        const int32_t left_trim = static_cast<int32_t>(static_cast<int64_t>(x0 - std::min(rectangle.l(), rectangle.r())) * dimensions.x() / width);
        const int32_t right_trim = static_cast<int32_t>(static_cast<int64_t>(std::max(rectangle.l(), rectangle.r()) - x1) * dimensions.x() / width);
        const int32_t top_trim = static_cast<int32_t>(static_cast<int64_t>(y0 - std::min(rectangle.t(), rectangle.b())) * dimensions.y() / height);
        const int32_t bottom_trim = static_cast<int32_t>(static_cast<int64_t>(std::max(rectangle.t(), rectangle.b()) - y1) * dimensions.y() / height);
        const int32_t sx0 = rectangle.l() <= rectangle.r() ? left_trim : right_trim;
        const int32_t sx1 = dimensions.x() - (rectangle.l() <= rectangle.r() ? right_trim : left_trim);
        const int32_t sy0 = rectangle.t() <= rectangle.b() ? top_trim : bottom_trim;
        const int32_t sy1 = dimensions.y() - (rectangle.t() <= rectangle.b() ? bottom_trim : top_trim);
        const bool xforward = rectangle.l() <= rectangle.r();
        const bool yforward = rectangle.t() <= rectangle.b();
        return {
            {static_cast<int16_t>(xforward ? x0 : x1), static_cast<int16_t>(xforward ? x1 : x0),
                static_cast<int16_t>(yforward ? y0 : y1), static_cast<int16_t>(yforward ? y1 : y0)},
            {static_cast<int16_t>(sx0), static_cast<int16_t>(sx1), static_cast<int16_t>(sy0), static_cast<int16_t>(sy1)},
            true
        };
    }
}
