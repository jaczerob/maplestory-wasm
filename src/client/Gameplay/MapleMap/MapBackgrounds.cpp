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
#include "MapBackgrounds.h"

#include "../../Constants.h"
#include "../../Graphics/GraphicsGL.h"

#include "nlnx/nx.hpp"

namespace jrc
{
    Background::Background(nl::node src)
    {
        nl::node backsrc = nl::nx::map["Back"];
        animated         = src["ani"].get_bool();
        animation        = backsrc[src["bS"] + ".img"]
                                  [animated ? "ani" : "back"]
                                  [src["no"]];
        opacity          = src["a"];
        flipped          = src["f"].get_bool();
        cx               = src["cx"];
        cy               = src["cy"];
        rx               = src["rx"];
        ry               = src["ry"];
        moveobj.set_x(src["x"]);
        moveobj.set_y(src["y"]);

        Type type = typebyid(src["type"]);
        settype(type);
    }

    void Background::settype(Type type)
    {
        if (cx == 0)
        {
            cx = animation.get_dimensions().x();
        }

        if (cy == 0)
        {
            cy = animation.get_dimensions().y();
        }

        // Some maps use an empty background sprite set to mean "solid black".
        // Treat those as non-renderable so tiled math never divides by zero.
        if (cx <= 0 || cy <= 0)
        {
            htile = 1;
            vtile = 1;
            return;
        }

        htile = 1;
        vtile = 1;
        switch (type)
        {
        case HTILED:
        case HMOVEA:
            htile = 2;
            break;
        case VTILED:
        case VMOVEA:
            vtile = 2;
            break;
        case TILED:
        case HMOVEB:
        case VMOVEB:
            htile = 2;
            vtile = 2;
            break;
        default:
            break;
        }

        switch (type)
        {
        case HMOVEA:
        case HMOVEB:
            moveobj.hspeed = rx / 16;
            break;
        case VMOVEA:
        case VMOVEB:
            moveobj.vspeed = ry / 16;
            break;
        default:
            break;
        }
    }

    void Background::draw(double viewx, double viewy, float alpha, Point<int16_t> view) const
    {
        if (cx <= 0 || cy <= 0)
        {
            return;
        }

        int32_t draw_htile = htile > 1 ? view.x() / cx + 3 : 1;
        int32_t draw_vtile = vtile > 1 ? view.y() / cy + 3 : 1;
        const int16_t woffset = view.x() / 2;
        const int16_t hoffset = view.y() / 2 - Constants::VIEWYOFFSET;

        double x;
        if (moveobj.hmobile())
        {
            x = moveobj.get_absolute_x(viewx, alpha);
        }
        else
        {
            double shift_x = rx * (woffset - viewx) / 100 + woffset;
            x = moveobj.get_absolute_x(shift_x, alpha);
        }

        double y;
        if (moveobj.vmobile())
        {
            y = moveobj.get_absolute_y(viewy, alpha);
        }
        else
        {
            double shift_y = ry * (hoffset - viewy) / 100 + hoffset;
            y = moveobj.get_absolute_y(shift_y, alpha);
        }

        if (draw_htile > 1)
        {
            while (x > 0)
            {
                x -= cx;
            }
            while (x < -cx)
            {
                x += cx;
            }
        }

        if (draw_vtile > 1)
        {
            while (y > 0)
            {
                y -= cy;
            }
            while (y < -cy)
            {
                y += cy;
            }
        }
        auto ix = static_cast<int16_t>(std::round(x));
        auto iy = static_cast<int16_t>(std::round(y));

        for (int32_t tx = 0; tx < cx * draw_htile; tx += cx)
        {
            for (int32_t ty = 0; ty < cy * draw_vtile; ty += cy)
            {
                animation.draw(
                    DrawArgument(
                        Point<int16_t>(static_cast<int16_t>(ix + tx), static_cast<int16_t>(iy + ty)),
                        flipped,
                        opacity / 255
                    ),
                    alpha
                );
            }
        }
    }

    void Background::update()
    {
        moveobj.move();
        animation.update();
    }


    MapBackgrounds::MapBackgrounds(nl::node src)
    {
        int16_t no = 0;
        nl::node back = src[std::to_string(no)];
        while (back.size() > 0)
        {
            if (back["bS"].get_string().empty())
            {
                no++;
                back = src[std::to_string(no)];
                continue;
            }

            bool front = back["front"].get_bool();
            if (front)
            {
                foregrounds.push_back(back);
            }
            else
            {
                backgrounds.push_back(back);
            }

            no++;
            back = src[std::to_string(no)];
        }
    }


    MapBackgrounds::MapBackgrounds() = default;

    void MapBackgrounds::drawbackgrounds(double viewx, double viewy, float alpha, Point<int16_t> view) const
    {
        for (auto& background : backgrounds)
        {
            background.draw(viewx, viewy, alpha, view);
        }
    }

    void MapBackgrounds::drawforegrounds(double viewx, double viewy, float alpha, Point<int16_t> view) const
    {
        for (auto& foreground : foregrounds)
        {
            foreground.draw(viewx, viewy, alpha, view);
        }
    }

    void MapBackgrounds::update()
    {
        for (auto& background : backgrounds)
        {
            background.update();
        }

        for (auto& foreground : foregrounds)
        {
            foreground.update();
        }
    }
}
