#pragma once
#include "../Character/Inventory/InventoryType.h"

#include <cstdint>

namespace jrc::shop_storage
{
    // NPC shop commands: buy names the offer index, sell and recharge a bag slot.
    void buy(int16_t offer, int32_t item_id, int32_t quantity);
    void sell(int16_t slot, int32_t item_id, int32_t quantity);
    void recharge(int16_t slot);
    void close_shop();
    // Storage commands: withdraw names the item's index within the shown tab.
    void withdraw(InventoryType::Id tab, uint8_t index);
    void deposit(int16_t slot, int32_t item_id, int32_t quantity);
    // Positive amounts withdraw mesos from storage, negative amounts deposit them.
    void transfer_meso(int32_t amount);
    void arrange();
    void close_storage();
}
