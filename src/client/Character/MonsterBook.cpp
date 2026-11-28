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
#include "MonsterBook.h"

namespace jrc
{
    Monsterbook::Monsterbook()
    {
        cover = 0;
    }

    void Monsterbook::set_cover(int32_t cov)
    {
        cover = cov;
        ++revision;
    }

    void Monsterbook::add_card(int32_t card_id, int8_t level)
    {
        cards[card_id] = level;
        ++revision;
    }

    void Monsterbook::set_summary(const Summary& value)
    {
        summary = value;
        ++revision;
    }

    void Monsterbook::clear()
    {
        cover = 0;
        cards.clear();
        summary = {};
        ++revision;
    }

    int8_t Monsterbook::get_level(int32_t card_id) const
    {
        const auto card = cards.find(card_id);
        return card == cards.end() ? 0 : card->second;
    }
}
