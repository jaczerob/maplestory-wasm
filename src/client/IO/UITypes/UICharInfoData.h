#pragma once
#include "../../Character/Look/CharLook.h"

#include <cstdint>
#include <optional>
#include <string>

// Game data the character info window reads; tests replace these definitions.
namespace jrc::char_info
{
    // Copy of the live look of a character in the field, the owner included, or none.
    std::optional<CharLook> look(int32_t character_id);
    // Item ID of a Cash Shop serial number, or 0 when the catalog has none.
    int32_t wish_item(int32_t sn);
    std::string mob_name(int32_t mob_id);
    std::string quest_name(int32_t quest_id);
}
