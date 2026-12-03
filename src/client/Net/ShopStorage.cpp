#include "ShopStorage.h"

#include "TypedField.h"

namespace jrc::shop_storage
{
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
}
