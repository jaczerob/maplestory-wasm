#pragma once
#include "field_state.pb.h"

#include <cstdint>
#include <string>

// Text for the D14 field presentation fields; TypedField's glue is in TypedPresentation.cpp.
namespace jrc::presentation
{
    // "[From Name (Ch. 2)] text"; channel 0 (this channel or a staff whisper) omits it, a recipient makes it "[To ...]".
    std::string whisper_line(const std::string& sender, const std::string& recipient, int32_t sender_channel,
        const std::string& text);
    // "Name is at Map (x, y)."
    std::string find_line(const std::string& name, const std::string& map, int32_t x, int32_t y);
    // The v83 Gachapon megaphone text.
    std::string gachapon_line(const std::string& winner, const std::string& town, const std::string& item);
    // One "Stat: +n" line per nonzero equipment stat, then the upgrade slots.
    std::string equipment_tooltip(const kitty_game_v1_EquipmentAttributes& equipment);
    // The owner's notice for a card already at level 5.
    std::string card_full_line(const std::string& card);
}
