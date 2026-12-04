#include "Appearance.h"

namespace jrc::game
{
    LookEntry look_entry(const kitty_game_v1_CharacterAppearance& look)
    {
        LookEntry entry{};
        entry.female = look.gender != 0;
        entry.skin = static_cast<uint8_t>(look.skin_color);
        entry.faceid = look.face_id;
        entry.hairid = look.hair_id;
        for (pb_size_t i = 0; i < look.equipped_items_count; ++i) {
            const auto& item = look.equipped_items[i];
            if (item.slot < 0 && item.slot > -100) entry.equips[static_cast<int8_t>(-item.slot)] = item.item_id;
        }
        for (pb_size_t i = 0; i < look.equipped_items_count; ++i) {
            const auto& item = look.equipped_items[i];
            if (item.slot > -101 || item.slot < -199) continue;
            const auto slot = static_cast<int8_t>(-item.slot - 100);
            if (entry.equips.count(slot)) entry.maskedequips[slot] = entry.equips[slot];
            entry.equips[slot] = item.item_id;
        }
        return entry;
    }
}
