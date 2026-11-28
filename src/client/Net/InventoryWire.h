#pragma once
#ifdef KITTY_TYPED_GAME
#include "field_state.pb.h"

#include "../Character/Inventory/InventoryType.h"

namespace jrc::game
{
    inline kitty_game_v1_InventoryKind inventory_kind(InventoryType::Id type)
    {
        switch (type) {
        case InventoryType::EQUIPPED: return kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPPED;
        case InventoryType::EQUIP: return kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT;
        case InventoryType::USE: return kitty_game_v1_InventoryKind_INVENTORY_KIND_CONSUMABLE;
        case InventoryType::SETUP: return kitty_game_v1_InventoryKind_INVENTORY_KIND_SETUP;
        case InventoryType::ETC: return kitty_game_v1_InventoryKind_INVENTORY_KIND_ETC;
        case InventoryType::CASH: return kitty_game_v1_InventoryKind_INVENTORY_KIND_CASH;
        default: return kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED;
        }
    }

    // Equipped slots are negative on the wire and positive in the client inventory.
    inline kitty_game_v1_InventorySlot wire_slot(InventoryType::Id type, int16_t slot)
    {
        return {inventory_kind(type), type == InventoryType::EQUIPPED ? -slot : slot};
    }
}
#endif
