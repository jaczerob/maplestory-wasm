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
#include "UIIcons.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace jrc
{
    namespace
    {
        using UIIcons::Glyph;

        constexpr double PI = 3.14159265358979323846;

        // Shapes use unit coordinates: x right, y down, the glyph square spans 0..1.
        struct P { double x, y; };

        double length(double x, double y) { return std::hypot(x, y); }

        bool disc(P p, P c, double r) { return length(p.x - c.x, p.y - c.y) <= r; }

        bool ring(P p, P c, double r, double thickness)
        {
            const double d = length(p.x - c.x, p.y - c.y);
            return d <= r && d >= r - thickness;
        }

        bool ellipse(P p, P c, double rx, double ry)
        {
            const double x = (p.x - c.x) / rx, y = (p.y - c.y) / ry;
            return x * x + y * y <= 1;
        }

        // Within r of segment ab.
        bool capsule(P p, P a, P b, double r)
        {
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
            return length(p.x - a.x - t * dx, p.y - a.y - t * dy) <= r;
        }

        bool box(P p, double l, double t, double r, double b, double radius = 0)
        {
            const double dx = std::max({l + radius - p.x, p.x - (r - radius), 0.0});
            const double dy = std::max({t + radius - p.y, p.y - (b - radius), 0.0});
            return p.x >= l && p.x <= r && p.y >= t && p.y <= b && dx * dx + dy * dy <= radius * radius;
        }

        // Even-odd fill of the closed polygon.
        bool polygon(P p, std::initializer_list<P> points)
        {
            bool in = false;
            P last = *(points.end() - 1);
            for (const P& next : points)
            {
                if ((next.y > p.y) != (last.y > p.y) &&
                    p.x < (last.x - next.x) * (p.y - next.y) / (last.y - next.y) + next.x)
                    in = !in;
                last = next;
            }
            return in;
        }

        bool person(P p, P head, double head_r, P body, double rx, double ry, double grow = 0)
        {
            return disc(p, head, head_r + grow) || (p.y <= 0.88 + grow && ellipse(p, body, rx + grow, ry + grow));
        }

        bool star(P p)
        {
            // Point-in-star: the inner pentagon or any of the five tips.
            const P c{0.5, 0.54};
            const auto at = [&](int k, double r) {
                const double angle = -PI / 2 + k * PI / 5;
                return P{c.x + r * std::cos(angle), c.y + r * std::sin(angle)};
            };
            for (int k = 0; k < 10; k += 2)
                if (polygon(p, {at(k - 1, 0.18), at(k, 0.43), at(k + 1, 0.18), c})) return true;
            return false;
        }

        bool gear(P p)
        {
            const double dx = p.x - 0.5, dy = p.y - 0.5, d = length(dx, dy);
            if (d < 0.13) return false;
            if (d <= 0.31) return true;
            const double step = PI / 4;
            const double angle = std::round(std::atan2(dy, dx) / step) * step;
            const double along = dx * std::cos(angle) + dy * std::sin(angle);
            const double across = -dx * std::sin(angle) + dy * std::cos(angle);
            return along <= 0.43 && std::abs(across) <= 0.075;
        }

        bool inside(Glyph glyph, P p)
        {
            switch (glyph)
            {
            case Glyph::SWORD:
                return polygon(p, {{0.285, 0.645}, {0.355, 0.715}, {0.815, 0.255}, {0.86, 0.14}, {0.745, 0.185}}) ||
                    capsule(p, {0.20, 0.60}, {0.40, 0.80}, 0.05) || capsule(p, {0.30, 0.70}, {0.19, 0.81}, 0.04) ||
                    disc(p, {0.165, 0.835}, 0.06);
            case Glyph::JUMP:
                return polygon(p, {{0.5, 0.12}, {0.86, 0.50}, {0.14, 0.50}}) || box(p, 0.37, 0.48, 0.63, 0.88, 0.05);
            case Glyph::PICKUP:
                return box(p, 0.27, 0.46, 0.745, 0.90, 0.14) || capsule(p, {0.32, 0.52}, {0.32, 0.22}, 0.05) ||
                    capsule(p, {0.445, 0.50}, {0.445, 0.14}, 0.05) || capsule(p, {0.57, 0.50}, {0.57, 0.18}, 0.05) ||
                    capsule(p, {0.695, 0.54}, {0.695, 0.29}, 0.05) || capsule(p, {0.30, 0.70}, {0.15, 0.50}, 0.055);
            case Glyph::TALK:
                return (ellipse(p, {0.5, 0.44}, 0.40, 0.31) || polygon(p, {{0.26, 0.62}, {0.44, 0.70}, {0.18, 0.88}})) &&
                    !disc(p, {0.32, 0.44}, 0.06) && !disc(p, {0.5, 0.44}, 0.06) && !disc(p, {0.68, 0.44}, 0.06);
            case Glyph::CHEVRON_LEFT:
                return capsule(p, {0.62, 0.18}, {0.34, 0.5}, 0.085) || capsule(p, {0.34, 0.5}, {0.62, 0.82}, 0.085);
            case Glyph::CHEVRON_RIGHT:
                return inside(Glyph::CHEVRON_LEFT, {1 - p.x, p.y});
            case Glyph::CHARACTER:
                return person(p, {0.5, 0.31}, 0.17, {0.5, 0.92}, 0.33, 0.36);
            case Glyph::INVENTORY:
                return (box(p, 0.18, 0.34, 0.82, 0.88, 0.12) && !box(p, 0.18, 0.50, 0.82, 0.535) &&
                    !box(p, 0.45, 0.56, 0.55, 0.65, 0.02)) || (p.y <= 0.36 && ring(p, {0.5, 0.36}, 0.20, 0.065));
            case Glyph::EQUIPMENT:
                return polygon(p, {{0.36, 0.14}, {0.5, 0.24}, {0.64, 0.14}, {0.90, 0.30}, {0.80, 0.50}, {0.70, 0.44},
                    {0.70, 0.88}, {0.30, 0.88}, {0.30, 0.44}, {0.20, 0.50}, {0.10, 0.30}});
            case Glyph::SKILLS:
                return star(p);
            case Glyph::QUESTS:
                return box(p, 0.38, 0.12, 0.62, 0.30, 0.10) ||
                    polygon(p, {{0.38, 0.22}, {0.62, 0.22}, {0.555, 0.64}, {0.445, 0.64}}) || disc(p, {0.5, 0.80}, 0.085);
            case Glyph::WORLD_MAP:
                return ring(p, {0.5, 0.5}, 0.40, 0.07) || (disc(p, {0.5, 0.5}, 0.40) &&
                    ((ellipse(p, {0.5, 0.5}, 0.18, 0.40) && !ellipse(p, {0.5, 0.5}, 0.12, 0.34)) ||
                    capsule(p, {0.1, 0.5}, {0.9, 0.5}, 0.03) || capsule(p, {0.1, 0.31}, {0.9, 0.31}, 0.025) ||
                    capsule(p, {0.1, 0.69}, {0.9, 0.69}, 0.025)));
            case Glyph::PARTY:
                return person(p, {0.38, 0.36}, 0.14, {0.38, 0.92}, 0.27, 0.33) ||
                    (person(p, {0.67, 0.28}, 0.12, {0.67, 0.80}, 0.22, 0.28) &&
                    !person(p, {0.38, 0.36}, 0.14, {0.38, 0.92}, 0.27, 0.33, 0.045));
            case Glyph::KEY_CONFIG:
            {
                if (!box(p, 0.08, 0.24, 0.92, 0.76, 0.08) || box(p, 0.28, 0.62, 0.72, 0.69)) return false;
                for (const double top : {0.32, 0.47})
                    for (int key = 0; key < 4; ++key)
                        if (box(p, 0.16 + key * 0.185, top, 0.30 + key * 0.185, top + 0.10)) return false;
                return true;
            }
            case Glyph::QUICK_SLOTS:
                return box(p, 0.14, 0.14, 0.47, 0.47, 0.07) || box(p, 0.53, 0.14, 0.86, 0.47, 0.07) ||
                    box(p, 0.14, 0.53, 0.47, 0.86, 0.07) || box(p, 0.53, 0.53, 0.86, 0.86, 0.07);
            case Glyph::OPTIONS:
                return gear(p);
            case Glyph::CASH_SHOP:
                return ((box(p, 0.12, 0.32, 0.88, 0.47, 0.03) || box(p, 0.18, 0.50, 0.82, 0.88, 0.04)) &&
                    !box(p, 0.415, 0, 0.445, 1) && !box(p, 0.555, 0, 0.585, 1)) ||
                    (p.y <= 0.32 && (ring(p, {0.39, 0.23}, 0.10, 0.045) || ring(p, {0.61, 0.23}, 0.10, 0.045)));
            case Glyph::TRADE:
                return capsule(p, {0.16, 0.35}, {0.66, 0.35}, 0.05) || polygon(p, {{0.62, 0.20}, {0.86, 0.35}, {0.62, 0.50}}) ||
                    capsule(p, {0.34, 0.67}, {0.84, 0.67}, 0.05) || polygon(p, {{0.38, 0.52}, {0.14, 0.67}, {0.38, 0.82}});
            case Glyph::QUIT:
                return capsule(p, {0.5, 0.12}, {0.5, 0.48}, 0.055) || (ring(p, {0.5, 0.54}, 0.34, 0.085) &&
                    std::abs(std::atan2(p.x - 0.5, 0.54 - p.y)) > 0.6);
            case Glyph::MENU:
                return capsule(p, {0.2, 0.28}, {0.8, 0.28}, 0.06) || capsule(p, {0.2, 0.5}, {0.8, 0.5}, 0.06) ||
                    capsule(p, {0.2, 0.72}, {0.8, 0.72}, 0.06);
            case Glyph::PLUS:
                return capsule(p, {0.2, 0.5}, {0.8, 0.5}, 0.075) || capsule(p, {0.5, 0.2}, {0.5, 0.8}, 0.075);
            case Glyph::MINUS:
                return capsule(p, {0.2, 0.5}, {0.8, 0.5}, 0.075);
            case Glyph::CLOSE:
                return capsule(p, {0.24, 0.24}, {0.76, 0.76}, 0.075) || capsule(p, {0.76, 0.24}, {0.24, 0.76}, 0.075);
            case Glyph::LOCK:
                return (box(p, 0.22, 0.46, 0.78, 0.88, 0.08) && !disc(p, {0.5, 0.64}, 0.07) &&
                    !box(p, 0.47, 0.64, 0.53, 0.78)) || (p.y <= 0.48 && ring(p, {0.5, 0.40}, 0.20, 0.07));
            case Glyph::CHEVRON_UP:
                return inside(Glyph::CHEVRON_LEFT, {p.y, p.x});
            case Glyph::CHEVRON_DOWN:
                return inside(Glyph::CHEVRON_UP, {p.x, 1 - p.y});
            case Glyph::FACE:
                return ring(p, {0.5, 0.5}, 0.38, 0.07) || disc(p, {0.38, 0.42}, 0.055) || disc(p, {0.62, 0.42}, 0.055) ||
                    (p.y > 0.56 && ring(p, {0.5, 0.5}, 0.22, 0.06));
            case Glyph::SIT:
                return box(p, 0.26, 0.14, 0.36, 0.62, 0.03) || box(p, 0.26, 0.50, 0.76, 0.60, 0.03) ||
                    box(p, 0.26, 0.58, 0.34, 0.88) || box(p, 0.68, 0.58, 0.76, 0.88);
            case Glyph::CROWN:
                return polygon(p, {{0.14, 0.74}, {0.14, 0.34}, {0.33, 0.52}, {0.5, 0.24}, {0.67, 0.52}, {0.86, 0.34},
                    {0.86, 0.74}}) || box(p, 0.14, 0.78, 0.86, 0.86, 0.02) || disc(p, {0.14, 0.30}, 0.06) ||
                    disc(p, {0.5, 0.19}, 0.06) || disc(p, {0.86, 0.30}, 0.06);
            case Glyph::SORT:
                // Three bars shortening downwards beside a down arrow.
                return capsule(p, {0.16, 0.28}, {0.54, 0.28}, 0.055) || capsule(p, {0.16, 0.5}, {0.44, 0.5}, 0.055) ||
                    capsule(p, {0.16, 0.72}, {0.34, 0.72}, 0.055) || capsule(p, {0.72, 0.16}, {0.72, 0.66}, 0.055) ||
                    polygon(p, {{0.56, 0.62}, {0.88, 0.62}, {0.72, 0.86}});
            case Glyph::CAP:
                return (p.y <= 0.60 && ellipse(p, {0.5, 0.60}, 0.32, 0.40)) || box(p, 0.12, 0.60, 0.88, 0.72, 0.05);
            case Glyph::GLASSES:
                return ring(p, {0.29, 0.54}, 0.17, 0.065) || ring(p, {0.71, 0.54}, 0.17, 0.065) ||
                    capsule(p, {0.44, 0.48}, {0.56, 0.48}, 0.035);
            case Glyph::EARRING:
                return ring(p, {0.5, 0.24}, 0.12, 0.05) || capsule(p, {0.5, 0.36}, {0.5, 0.50}, 0.035) ||
                    disc(p, {0.5, 0.70}, 0.15) || polygon(p, {{0.5, 0.46}, {0.37, 0.64}, {0.63, 0.64}});
            case Glyph::PANTS:
                return polygon(p, {{0.24, 0.14}, {0.76, 0.14}, {0.84, 0.88}, {0.58, 0.88}, {0.5, 0.42}, {0.42, 0.88},
                    {0.16, 0.88}});
            case Glyph::SHOES:
                return box(p, 0.28, 0.16, 0.56, 0.70, 0.04) || box(p, 0.28, 0.54, 0.86, 0.82, 0.12);
            case Glyph::GLOVE:
                // A mitten with its thumb out and a cuff.
                return box(p, 0.30, 0.14, 0.72, 0.72, 0.18) || capsule(p, {0.34, 0.56}, {0.17, 0.40}, 0.07) ||
                    box(p, 0.28, 0.76, 0.74, 0.88, 0.03);
            case Glyph::CAPE:
                return polygon(p, {{0.36, 0.16}, {0.64, 0.16}, {0.84, 0.86}, {0.5, 0.78}, {0.16, 0.86}}) ||
                    capsule(p, {0.30, 0.16}, {0.70, 0.16}, 0.045);
            case Glyph::SHIELD:
                return polygon(p, {{0.5, 0.12}, {0.82, 0.24}, {0.78, 0.56}, {0.5, 0.88}, {0.22, 0.56}, {0.18, 0.24}});
            case Glyph::RING:
                return ring(p, {0.5, 0.60}, 0.27, 0.08) || polygon(p, {{0.5, 0.12}, {0.63, 0.24}, {0.5, 0.36}, {0.37, 0.24}});
            case Glyph::PENDANT:
                return capsule(p, {0.22, 0.14}, {0.5, 0.48}, 0.03) || capsule(p, {0.78, 0.14}, {0.5, 0.48}, 0.03) ||
                    disc(p, {0.5, 0.68}, 0.15) || polygon(p, {{0.5, 0.44}, {0.37, 0.62}, {0.63, 0.62}});
            case Glyph::MEDAL:
                return polygon(p, {{0.26, 0.10}, {0.44, 0.10}, {0.56, 0.44}, {0.42, 0.48}}) ||
                    polygon(p, {{0.74, 0.10}, {0.56, 0.10}, {0.44, 0.44}, {0.58, 0.48}}) ||
                    ring(p, {0.5, 0.66}, 0.22, 0.06) || disc(p, {0.5, 0.66}, 0.10);
            case Glyph::BELT:
            {
                // A strap through a square buckle.
                const bool buckle = box(p, 0.36, 0.28, 0.64, 0.72, 0.04);
                return (buckle && !box(p, 0.44, 0.38, 0.56, 0.62)) || (!buckle && box(p, 0.08, 0.40, 0.92, 0.60, 0.04));
            }
            case Glyph::POTION:
                return box(p, 0.36, 0.10, 0.64, 0.19, 0.03) || box(p, 0.41, 0.17, 0.59, 0.40) || disc(p, {0.5, 0.62}, 0.27);
            case Glyph::BOX:
                // A crate under a wider lid, with a hand slot.
                return box(p, 0.12, 0.20, 0.88, 0.36, 0.04) ||
                    (box(p, 0.17, 0.40, 0.83, 0.86, 0.04) && !box(p, 0.40, 0.50, 0.60, 0.58, 0.04));
            case Glyph::SWAP:
            {
                // Two arrows chasing each other round a circle: the upper arc ends in a down arrow on the left.
                const auto half = [](P q) {
                    return (ring(q, {0.5, 0.5}, 0.30, 0.08) && q.y < 0.46 && q.x < 0.66) ||
                        polygon(q, {{0.06, 0.44}, {0.34, 0.44}, {0.20, 0.64}});
                };
                return half(p) || half({1 - p.x, 1 - p.y});
            }
            case Glyph::CHECK:
                return capsule(p, {0.18, 0.52}, {0.40, 0.74}, 0.09) || capsule(p, {0.40, 0.74}, {0.82, 0.28}, 0.09);
            case Glyph::MALE:
                return ring(p, {0.40, 0.60}, 0.26, 0.09) || capsule(p, {0.58, 0.42}, {0.84, 0.16}, 0.045) ||
                    polygon(p, {{0.56, 0.10}, {0.90, 0.10}, {0.90, 0.44}});
            case Glyph::FEMALE:
                return ring(p, {0.5, 0.36}, 0.26, 0.09) || capsule(p, {0.5, 0.60}, {0.5, 0.92}, 0.045) ||
                    capsule(p, {0.34, 0.78}, {0.66, 0.78}, 0.045);
            case Glyph::CHANNEL:
                // Three bars rising to the right, like signal strength.
                return box(p, 0.14, 0.58, 0.32, 0.86, 0.04) || box(p, 0.41, 0.37, 0.59, 0.86, 0.04) ||
                    box(p, 0.68, 0.14, 0.86, 0.86, 0.04);
            case Glyph::BUDDY:
                // A heart: two lobes over a point.
                return disc(p, {0.33, 0.37}, 0.19) || disc(p, {0.67, 0.37}, 0.19) ||
                    polygon(p, {{0.15, 0.45}, {0.85, 0.45}, {0.5, 0.84}});
            case Glyph::GUILD:
                // A pennant on a pole.
                return capsule(p, {0.26, 0.12}, {0.26, 0.88}, 0.06) ||
                    polygon(p, {{0.32, 0.14}, {0.86, 0.32}, {0.32, 0.52}});
            case Glyph::BOOK:
                // An open book: two pages rising from the spine to their outer edges.
                return polygon(p, {{0.10, 0.24}, {0.47, 0.34}, {0.47, 0.84}, {0.10, 0.74}}) ||
                    polygon(p, {{0.53, 0.34}, {0.90, 0.24}, {0.90, 0.74}, {0.53, 0.84}});
            case Glyph::MAIL:
                // An envelope: a rounded card with its flap's V cut out.
                return box(p, 0.10, 0.24, 0.90, 0.76, 0.06) && !capsule(p, {0.16, 0.32}, {0.5, 0.56}, 0.04) &&
                    !capsule(p, {0.84, 0.32}, {0.5, 0.56}, 0.04);
            case Glyph::FAMILY:
                // A tree: a senior's head over two juniors', joined by a bracket.
                return disc(p, {0.5, 0.24}, 0.14) || disc(p, {0.24, 0.76}, 0.13) || disc(p, {0.76, 0.76}, 0.13) ||
                    capsule(p, {0.5, 0.38}, {0.5, 0.52}, 0.045) || capsule(p, {0.24, 0.52}, {0.76, 0.52}, 0.045) ||
                    capsule(p, {0.24, 0.52}, {0.24, 0.63}, 0.045) || capsule(p, {0.76, 0.52}, {0.76, 0.63}, 0.045);
            case Glyph::COUNT:
                break;
            }
            return false;
        }
    }

    std::vector<uint8_t> UIIcons::glyph_mask(Glyph glyph, int16_t size)
    {
        const double unit = std::max<int16_t>(size, 1);
        return UIStyle::coverage_mask(size, size, [=](double x, double y) { return inside(glyph, {x / unit, y / unit}); });
    }

    std::vector<uint8_t> UIIcons::glyph_rgba(Glyph glyph, int16_t size)
    {
        const auto mask = glyph_mask(glyph, size);
        std::vector<uint8_t> rgba(mask.size() * 4, 255);
        for (size_t i = 0; i < mask.size(); ++i) rgba[i * 4 + 3] = mask[i];
        return rgba;
    }

    Rectangle<int16_t> UIIcons::centered_square(const Rectangle<int16_t>& bounds, int16_t size)
    {
        size = static_cast<int16_t>(std::clamp<int>(size, 0, std::min(bounds.width(), bounds.height())));
        const auto left = static_cast<int16_t>(bounds.l() + (bounds.width() - size) / 2);
        const auto top = static_cast<int16_t>(bounds.t() + (bounds.height() - size) / 2);
        return {left, static_cast<int16_t>(left + size), top, static_cast<int16_t>(top + size)};
    }

    Rectangle<int16_t> UIIcons::glyph_bounds(const Rectangle<int16_t>& bounds, int percent)
    {
        return centered_square(bounds, static_cast<int16_t>(std::min(bounds.width(), bounds.height()) * percent / 100));
    }

    void UIIcons::draw_glyph_in(Glyph glyph, const Rectangle<int16_t>& square, const Color& color, bool shadow)
    {
        const auto make = [glyph, size = square.width()]() { return glyph_rgba(glyph, size); };
        const Point<int16_t> offset(1, 1);
        if (shadow)
            UIStyle::draw_generated(static_cast<int>(glyph), {square.getlt() + offset, square.getrb() + offset},
                UIStyle::SHADOW, make);
        UIStyle::draw_generated(static_cast<int>(glyph), square, color, make);
    }

    void UIIcons::draw_glyph(Glyph glyph, const Rectangle<int16_t>& bounds, const Color& color, bool shadow)
    {
        draw_glyph_in(glyph, glyph_bounds(bounds), color, shadow);
    }

    GlyphButton::GlyphButton(UIIcons::Glyph icon) : glyph(icon)
    {
        state = NORMAL;
        active = false;
    }

    void GlyphButton::draw(Point<int16_t> parentpos) const
    {
        if (!active) return;
        const auto area = bounds(parentpos);
        if (state == MOUSEOVER || state == PRESSED)
            UIStyle::draw_circle(area, state == PRESSED ? UIStyle::HUD_STRONG : UIStyle::HUD_FILL);
        UIIcons::draw_glyph_in(glyph, glyph_size > 0 ? UIIcons::centered_square(area, glyph_size) :
            UIIcons::glyph_bounds(area), Color::WHITE, true);
    }

    Rectangle<int16_t> GlyphButton::bounds(Point<int16_t> parentpos) const
    {
        return {area.getlt() + parentpos, area.getrb() + parentpos};
    }

    void GlyphButton::place(const Rectangle<int16_t>& new_area, int16_t new_glyph_size)
    {
        area = new_area;
        glyph_size = new_glyph_size;
        active = area.width() > 0 && area.height() > 0;
    }
}
