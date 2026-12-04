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

#include "../Spawn.h"
#include "../../Graphics/Animation.h"

#include <array>
#include <functional>
#include <map>
#include <queue>

namespace jrc
{
    class Drop;

    class MapDrops
    {
    public:
        MapDrops();

        // Initialize the meso icons.
        void init();

        // Draw all drops on a layer.
        void draw(Layer::Id layer, double viewx, double viewy, float alpha) const;
        // Update all drops.
        void update(const Physics& physics);

        // Spawn a new drop.
        void spawn(DropSpawn&& spawn);
        // Remove a drop.
        void remove(int32_t oid, int8_t mode, const PhysicsObject* looter);
        // Remove all drops.
        void clear();

        // Claim the closest lootable drop at the position without a pending request, at most once per interval.
        // accepts, when set, takes the drop's object ID and item ID (zero for mesos) and skips refused drops.
        using Loot = std::pair<int32_t, Point<int16_t>>;
        using Accepts = std::function<bool(int32_t oid, int32_t item_id)>;
        Loot find_loot_at(Point<int16_t> playerpos, const Accepts& accepts = {});
        // The closest accepted lootable drop without a pending request within range of center horizontally and on
        // about its level; claims nothing. {0, {}} when there is none.
        Loot find_loot_near(Point<int16_t> center, int16_t range, const Accepts& accepts) const;

    private:
        void try_pickup(int32_t oid, const Drop& drop, Point<int16_t> playerpos,
            int32_t& closest_distance_sq, Loot& closest_loot) const;

        MapObjects drops;

        enum MesoIcon
        {
            BRONZE, GOLD, BUNDLE, BAG,
            NUM_ICONS
        };
        std::array<Animation, NUM_ICONS> mesoicons;
        // Milliseconds of updates; requests map each claimed oid to the time its request lapses.
        uint64_t elapsed = 0;
        uint64_t next_request = 0;
        std::map<int32_t, uint64_t> requests;

        std::queue<DropSpawn> spawns;
    };
}
