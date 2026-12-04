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
#include "../Template/EnumMap.h"

#include "nlnx/node.hpp"

#include <cstdint>

namespace jrc
{
    namespace CharEffect
    {
        // Character effects from Effect.wz
        enum Id
        {
            LEVELUP,
            JOBCHANGE,
            SCROLL_SUCCESS,
            SCROLL_FAILURE,
            MONSTER_CARD,
            CATCH_SUCCESS,
            LENGTH
        };

        extern const EnumMap<Id, const char*> PATHS;

        // A cash effect item's animation (Item/Cash/0501.img): default, standing or first layer, else its own frames.
        nl::node item_effect(int32_t item_id);
        // A script item buff's art (D14): Effect/ItemEff.img/<item> when it has frames, else BasicEff.img/Buff.
        nl::node item_buff(int32_t item_id);
    }
}
