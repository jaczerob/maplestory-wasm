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
#include "MapObjects.h"

#include "../Combat/Attack.h"
#include "../Spawn.h"

#include <queue>

namespace jrc
{
    // Collection of reactors on a map.
    class MapReactors
    {
    public:
        // Draw all reactors on a layer.
        void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;
        // Update all reactors.
        void update(const Physics& physics);

        // Spawn a new reactor.
        void spawn(ReactorSpawn&& spawn);
        // Remove a reactor.
        void remove(int32_t oid, int8_t state, Point<int16_t> position);
        // Update a reactor after a server-confirmed hit.
        // An odd v83 hit stance faces left and mirrors the hit animation.
        void hit(int32_t oid, int8_t state, Point<int16_t> position, bool flip = false);
        // Whether a reactor is present and not yet destroyed.
        bool is_active(int32_t oid) const;
        // Send hits to reactors inside a close attack's range.
        void send_attack(const Attack& attack);
        // Remove all reactors.
        void clear();

    private:
        MapObjects reactors;

        std::queue<ReactorSpawn> spawns;
    };
}
