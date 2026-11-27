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
#include "../Physics/PhysicsObject.h"

#include "../../Console.h"
#include "../../Constants.h"
#include "../../Graphics/Texture.h"
#include "../../Graphics/Animation.h"

#include <vector>

namespace jrc
{
    class Background
    {
    public:
        Background(nl::node src);

        // view: the visible size in map pixels, centred on the camera.
        void draw(double viewx, double viewy, float alpha, Point<int16_t> view) const;
        void update();

    private:
        enum Type
        {
            NORMAL,
            HTILED,
            VTILED,
            TILED,
            HMOVEA,
            VMOVEA,
            HMOVEB,
            VMOVEB
        };

        static Type typebyid(int32_t id)
        {
            if (id >= NORMAL && id <= VMOVEB)
                return static_cast<Type>(id);

            Console::get().print("Unhandled background type: " + std::to_string(id));

            return NORMAL;
        }

        void settype(Type type);

        Animation animation;
        bool animated;
        int16_t cx;
        int16_t cy;
        double rx;
        double ry;
        int16_t htile;
        int16_t vtile;
        float opacity;
        bool flipped;

        MovingObject moveobj;
    };


    class MapBackgrounds
    {
    public:
        MapBackgrounds(nl::node src);
        MapBackgrounds();

        // view: the visible size in map pixels; the game world's by default.
        void drawbackgrounds(double viewx, double viewy, float alpha, Point<int16_t> view = world_view()) const;
        void drawforegrounds(double viewx, double viewy, float alpha, Point<int16_t> view = world_view()) const;
        void update();

    private:
        static Point<int16_t> world_view() { return {Constants::worldwidth(), Constants::worldheight()}; }

        std::vector<Background> backgrounds;
        std::vector<Background> foregrounds;
    };
}
