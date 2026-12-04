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
#include "CharEffect.h"

#include "nlnx/nx.hpp"

#include <string>

namespace jrc
{
    const EnumMap<CharEffect::Id, const char*> CharEffect::PATHS =
    {
        "LevelUp", "JobChanged",
        "Enchant/Success", "Enchant/Failure",
        "MonsterBook/cardGet", "Catch/Success"
    };

    nl::node CharEffect::item_effect(int32_t item_id)
    {
        const nl::node effect = nl::nx::item["Cash"]["0" + std::to_string(item_id / 10000) + ".img"]
            ["0" + std::to_string(item_id)]["effect"];
        for (const char* name : {"default", "stand1", "0"})
            if (const nl::node art = effect[name]; art.size() > 0 && art.data_type() != nl::node::type::bitmap)
                return art;
        return effect;
    }

    nl::node CharEffect::item_buff(int32_t item_id)
    {
        const nl::node art = nl::nx::effect["ItemEff.img"][std::to_string(item_id)];
        return art.size() > 0 ? art : nl::nx::effect["BasicEff.img"]["Buff"];
    }
}
