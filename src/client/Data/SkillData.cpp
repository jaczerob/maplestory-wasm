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
#include "SkillData.h"

#include "../Util/Misc.h"

#include <unordered_set>

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

namespace jrc
{
    SkillData::SkillData(int32_t id)
    {
        // Locate sources
        std::string strid = string_format::extend_id(id, 7);
        nl::node src = source(id);
        nl::node strsrc = nl::nx::string["Skill.img"][strid];


        // Load icons
        icons = { src["icon"], src["iconDisabled"], src["iconMouseOver"] };


        // Load strings
        name = strsrc["name"].get_string();
        desc = strsrc["desc"].get_string();

        for (int32_t level = 1; nl::node sub = strsrc["h" + std::to_string(level)]; level++)
        {
            levels.emplace(level, sub);
        }


        // Load stats
        nl::node levelsrc = src["level"];
        for (auto sub : levelsrc)
        {
            float damage = (float)sub["damage"] / 100;
            int32_t matk = sub["mad"];
            int32_t fixdamage = sub["fixdamage"];
            int32_t mastery = sub["mastery"];
            uint8_t  attackcount = (uint8_t)sub["attackCount"].get_integer(1);
            uint8_t  mobcount = (uint8_t)sub["mobCount"].get_integer(1);
            uint8_t bulletcount = (uint8_t)sub["bulletCount"].get_integer(1);
            int16_t bulletcost = (int16_t)sub["bulletConsume"].get_integer(bulletcount);
            int32_t hpcost = sub["hpCon"];
            int32_t mpcost = sub["mpCon"];
            int32_t hp = sub["hp"];
            int32_t mp = sub["mp"];
            int32_t time = sub["time"];
            float chance = (float)sub["prop"].get_real(100.0) / 100;
            float critical = 0.0f;
            float ignoredef = 0.0f;
            float hrange = (float)sub["range"].get_real(100.0) / 100;
            Rectangle<int16_t> range = sub;
            int32_t level = string_conversion::or_default<int32_t>(sub.name(), -1);
            stats.emplace(
                std::piecewise_construct,
                std::forward_as_tuple(level),
                std::forward_as_tuple(damage, matk, fixdamage, mastery, attackcount, mobcount,
                    bulletcount, bulletcost, hpcost, mpcost, hp, mp, time, chance, critical, ignoredef, hrange, range)
            );
        }

        element = src["elemAttr"].get_string();
        reqweapon = Weapon::by_value(100 + (int32_t)src["weapon"]);
        masterlevel = static_cast<int32_t>(stats.size());
        flags = flags_of(id);
        passive = (id % 10000) / 1000 == 0 && !(flags & ATTACK);
        invisible = src["invisible"].get_bool();
    }

    nl::node SkillData::source(int32_t id)
    {
        const std::string strid = string_format::extend_id(id, 7);
        return nl::nx::skill[strid.substr(0, strid.size() - 4) + ".img"]["skill"][strid];
    }

    int32_t SkillData::flags_of(int32_t id) const
    {
        // Only direct attacks use attack packets; areas, summons, Slow and Seal use SPECIAL_MOVE.
        static const std::unordered_set<int32_t> attacks = {
            // Beginner variants.
            1000, 10001000, 20001000,
            // Warriors.
            1001004, 1001005, 1111003, 1111004, 1111005, 1111006, 1111008, 1121006, 1121008,
            1211002, 1221007, 1221009, 1221011, 1311001, 1311002, 1311003, 1311004, 1311005, 1311006, 1321003,
            // Magicians, including Heal's undead-damage attack.
            2001004, 2001005, 2101004, 2101005, 2111002, 2111006, 2121001, 2121003, 2121006, 2121007,
            2201004, 2201005, 2211002, 2211003, 2211006, 2221001, 2221003, 2221006, 2221007,
            2301002, 2301005, 2311004, 2321001, 2321007, 2321008,
            // Bowmen.
            3001004, 3001005, 3101005, 3111003, 3111004, 3111006, 3121003, 3121004,
            3201005, 3211003, 3211004, 3211006, 3221001, 3221003, 3221007,
            // Thieves.
            4001002, 4001334, 4001344, 4101005, 4111004, 4111005, 4121007,
            4201004, 4211002, 4211004, 4211006, 4221001, 4221007,
            // Pirates; Burst Fire is an active attack despite its passive-style ID.
            5001001, 5001002, 5001003, 5101002, 5101003, 5101004, 5111002, 5111004,
            5121001, 5121002, 5121004, 5121005, 5121007, 5201001, 5201004, 5201006,
            5210000, 5211004, 5211005, 5221003, 5221004, 5221007, 5221008, 5221009,
            // Cygnus Knights and Aran's direct charge attack.
            11001002, 11001003, 11101002, 11111002, 11111003, 11111004, 11111006,
            12001003, 12101002, 12101006, 12111003, 12111006,
            13001003, 13101002, 13101005, 13111001, 13111002, 13111006, 13111007,
            14001004, 14101006, 14111001, 14111002, 14111005,
            15001001, 15001002, 15101003, 15101005, 15111001, 21100002
        };
        return attacks.count(id) ? ATTACK : NONE;
    }

    bool SkillData::is_passive() const
    {
        return passive;
    }

    bool SkillData::is_attack() const
    {
        return !passive && (flags & ATTACK);
    }

    bool SkillData::is_invisible() const
    {
        return invisible;
    }

    int32_t SkillData::get_masterlevel() const
    {
        return masterlevel;
    }

    Weapon::Type SkillData::get_required_weapon() const
    {
        return reqweapon;
    }

    const SkillData::Stats& SkillData::get_stats(int32_t level) const
    {
        auto iter = stats.find(level);
        if (iter == stats.end())
        {
            static constexpr Stats null_stats{ 0.0f, 0, 0, 0, 0,
                0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, {} };
            return null_stats;
        }
        return iter->second;
    }

    const std::string& SkillData::get_name() const
    {
        return name;
    }

    const std::string& SkillData::get_desc() const
    {
        return desc;
    }

    const std::string& SkillData::get_level_desc(int32_t level) const
    {
        auto iter = levels.find(level);
        if (iter == levels.end())
        {
            static const std::string null_level = "Missing level description.";
            return null_level;
        }
        else
        {
            return iter->second;
        }
    }

    const Texture& SkillData::get_icon(Icon icon) const
    {
        return icons[icon];
    }
}
