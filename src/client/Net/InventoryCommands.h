#pragma once
#include "../Character/Inventory/InventoryType.h"
#include "../Character/Look/EquipSlot.h"

#include <cstdint>

namespace jrc::inventory_commands
{
    // Bag slots are positive. `worn` is the client's equipped slot, which adds 100 for cash.
    void move(InventoryType::Id tab, int16_t source, int16_t destination);
    void drop(InventoryType::Id tab, int16_t slot, int32_t quantity);
    void equip(int16_t source, Equipslot::Id slot, bool cash);
    // Destination 0 drops the worn item, which the server refuses.
    void unequip(int16_t worn, int16_t destination);
    void use(int16_t slot, int32_t item_id);
    // Applies the USE-tab scroll at `source` to the worn item at `slot`.
    void scroll(int16_t source, Equipslot::Id slot);
    void gather(InventoryType::Id tab);
    void sort(InventoryType::Id tab);
}
