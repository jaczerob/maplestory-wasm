#include "ShopStorage.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/NpcInteractionPackets.h"
#endif

namespace jrc::shop_storage
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void buy(int16_t offer, int32_t item_id, int32_t quantity) { TypedField::get().buy(offer, item_id, quantity); }
    void sell(int16_t slot, int32_t item_id, int32_t quantity) { TypedField::get().sell(slot, item_id, quantity); }
    void recharge(int16_t slot) { TypedField::get().recharge(slot); }
    void close_shop() { TypedField::get().close_shop(); }
    void withdraw(InventoryType::Id tab, uint8_t index) { TypedField::get().withdraw(tab, index); }
    void deposit(int16_t slot, int32_t item_id, int32_t quantity) { TypedField::get().deposit(slot, item_id, quantity); }
    void transfer_meso(int32_t amount) { TypedField::get().transfer_meso(amount); }
    void arrange() { TypedField::get().arrange_storage(); }
    void close_storage() { TypedField::get().close_storage(); }
#else
    void buy(int16_t offer, int32_t item_id, int32_t quantity) { NpcShopActionPacket(offer, item_id, quantity, true).dispatch(); }
    void sell(int16_t slot, int32_t item_id, int32_t quantity) { NpcShopActionPacket(slot, item_id, quantity, false).dispatch(); }
    void recharge(int16_t slot) { NpcShopActionPacket(slot).dispatch(); }
    void close_shop() { NpcShopActionPacket().dispatch(); }
    void withdraw(InventoryType::Id tab, uint8_t index) { StorageActionPacket(tab, index).dispatch(); }
    void deposit(int16_t slot, int32_t item_id, int32_t quantity) { StorageActionPacket(slot, item_id, quantity).dispatch(); }
    void transfer_meso(int32_t amount) { StorageActionPacket(amount).dispatch(); }
    void arrange() { StorageActionPacket::sort().dispatch(); }
    void close_storage() { StorageActionPacket::leave().dispatch(); }
#endif
}
