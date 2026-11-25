#pragma once

#include <cstdint>
#include <vector>

namespace jrc
{
    struct CharEntry;
    struct World;

    namespace bot
    {
        bool login_result(int32_t reason);
        void server_list(const std::vector<World>& worlds, bool complete);
        void character_list(const std::vector<CharEntry>& characters, int8_t pic);
    }
}
