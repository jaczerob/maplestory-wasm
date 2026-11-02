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
#include "Texture.h"
#include "GraphicsGL.h"
#include "DrawBounds.h"

#include "../Configuration.h"

#include "nlnx/nx.hpp"

#include <limits>

namespace jrc
{
    Texture::Texture(nl::node src)
    {
        if (src.data_type() == nl::node::type::bitmap)
        {
            // A source link shares pixels, not placement. The referencing
            // canvas keeps its own origin even when the artwork comes from a
            // different window (for example, NPC OK reuses a shop button).
            origin = src["origin"];
            std::string link = src["source"];
            if (!link.empty())
            {
                nl::node srcfile = src;
                while (srcfile != srcfile.root())
                {
                    srcfile = srcfile.root();
                }
                src = srcfile.resolve(link.substr(link.find('/') + 1));
            }

            bitmap = src;
            dimensions = Point<int16_t>(bitmap.width(),  bitmap.height());

            GraphicsGL::get().addbitmap(bitmap);
        }
    }

    Texture::Texture() {}

    Texture::~Texture() {}

    void Texture::draw(const DrawArgument& args) const
    {
        size_t id = bitmap.id();
        if (id == 0)
            return;

        const auto rect = args.get_rectangle(origin, dimensions);
        if (args.has_clip())
        {
            // shortcut: rotated sprites need GPU scissoring; portrait draws are axis-aligned.
            const auto clipped = clip_texture_region(rect, dimensions, args.get_clip());
            if (!clipped.visible) return;
            if (!args.get_color().invisible())
                DrawBounds::check(clipped.destination, DrawBounds::Kind::TEXTURE, id);
            GraphicsGL::get().draw_region(bitmap, clipped.destination, args.get_color(), clipped.source);
            return;
        }
        if (!args.get_color().invisible())
            DrawBounds::check(rect, DrawBounds::Kind::TEXTURE, id);
        GraphicsGL::get().draw(bitmap, rect, args.get_color(), args.get_angle());
    }

    void Texture::draw_clipped(const DrawArgument& args, Range<int16_t> vertical) const
    {
        if (bitmap.id() == 0) return;
        const auto rect = args.get_rectangle(origin, dimensions);
        const auto top = std::max(rect.t(), vertical.first());
        const auto bottom = std::min(rect.b(), vertical.second());
        if (top < bottom && !args.get_color().invisible())
            DrawBounds::check({rect.l(), rect.r(), top, bottom}, DrawBounds::Kind::TEXTURE, bitmap.id());
        GraphicsGL::get().draw_clipped(bitmap, rect, args.get_color(), vertical);
    }

    void Texture::draw_region(const DrawArgument& args, Rectangle<int16_t> source) const
    {
        const int32_t left = source.l(), right = source.r();
        const int32_t top = source.t(), bottom = source.b();
        if (bitmap.id() == 0 || left < 0 || top < 0 || right <= left || bottom <= top ||
            right > bitmap.width() || bottom > bitmap.height())
            return;

        const int32_t origin_x = static_cast<int32_t>(origin.x()) - left;
        const int32_t origin_y = static_cast<int32_t>(origin.y()) - top;
        if (origin_x < std::numeric_limits<int16_t>::min() || origin_x > std::numeric_limits<int16_t>::max() ||
            origin_y < std::numeric_limits<int16_t>::min() || origin_y > std::numeric_limits<int16_t>::max())
            return;
        const Point<int16_t> region_origin{static_cast<int16_t>(origin_x), static_cast<int16_t>(origin_y)};
        const Point<int16_t> region_size{
            static_cast<int16_t>(right - left), static_cast<int16_t>(bottom - top)};
        const auto rect = args.get_rectangle(region_origin, region_size);
        if (!args.get_color().invisible())
            DrawBounds::check(rect, DrawBounds::Kind::TEXTURE, bitmap.id());
        GraphicsGL::get().draw_region(bitmap, rect, args.get_color(), source);
    }

    void Texture::shift(Point<int16_t> amount)
    {
        origin -= amount;
    }

    bool Texture::is_valid() const
    {
        return bitmap.id() > 0;
    }

    int16_t Texture::width() const
    {
        return dimensions.x();
    }

    int16_t Texture::height() const
    {
        return dimensions.y();
    }

    Point<int16_t> Texture::get_origin() const
    {
        return origin;
    }

    Point<int16_t> Texture::get_dimensions() const
    {
        return dimensions;
    }
}
