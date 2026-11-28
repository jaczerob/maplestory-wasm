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
#include <cstdint>
#include <map>

namespace jrc
{
    // Class that represents the monster card collection of an individual character.
    class Monsterbook
    {
    public:
        // Book level, card counts and the cover's monster (0 when unresolved) as the typed server reports them.
        struct Summary { uint32_t level = 0, normal = 0, special = 0, total = 0; int32_t cover_mob = 0; };

        Monsterbook();

        void set_cover(int32_t);
        // Sets a card's level (copies collected), keyed by card item ID.
        void add_card(int32_t card_id, int8_t level);
        void set_summary(const Summary& value);
        // Empties the book for a full replacement.
        void clear();

        int32_t get_cover() const { return cover; }
        // Collected cards by card item ID, ascending.
        const std::map<int32_t, int8_t>& get_cards() const { return cards; }
        // A card's level, 0 when not collected.
        int8_t get_level(int32_t card_id) const;
        const Summary& get_summary() const { return summary; }
        // Grows with every change, so views can refresh without a hook.
        uint64_t get_revision() const { return revision; }
    private:
        int32_t cover;
        std::map<int32_t, int8_t> cards;
        Summary summary;
        uint64_t revision = 0;
    };
}

