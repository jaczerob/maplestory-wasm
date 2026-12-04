#pragma once

#include "client/Net/Login.h"
#include "client/Template/Point.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

// Game data behind the character info window (IO/UITypes/UICharInfoData.h) and preview draws.
namespace test_support
{
    // Characters with a field look; Cash Shop SN to item ID; monster and quest names.
    inline std::set<int32_t> field_looks;
    inline std::map<int32_t, int32_t> wish_items;
    inline std::map<int32_t, std::string> mob_names, quest_names;
    // Feet position of every CharLook draw, and the entry of every CharLook built from one.
    inline std::vector<jrc::Point<int16_t>> look_draws;
    inline std::vector<jrc::LookEntry> built_looks;

    inline void reset_char_info_data()
    {
        field_looks.clear();
        wish_items.clear();
        mob_names.clear();
        quest_names.clear();
        look_draws.clear();
        built_looks.clear();
    }
}
