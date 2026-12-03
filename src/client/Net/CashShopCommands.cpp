#include "CashShopCommands.h"

#include "TypedField.h"

namespace jrc::cash_shop
{
    using game::TypedField;

    void enter() { TypedField::get().enter_cash_shop(); }
    void leave() { TypedField::get().leave_cash_shop(); }
    void buy(int32_t sn, int32_t currency, uint8_t, int32_t price) { TypedField::get().buy_cash(sn, currency, price); }

    void gift(int32_t sn, int32_t, const std::string& recipient, const std::string& message, int32_t price)
    {
        TypedField::get().gift_cash(sn, recipient, message, price);
    }

    void move(int64_t id, InventoryType::Id, bool to_locker) { TypedField::get().move_cash(id, to_locker); }
    void coupon(const std::string& code) { TypedField::get().redeem_coupon(code); }
    void expand(int32_t currency, uint8_t type) { TypedField::get().expand_cash(currency, type); }
    void save_wishlist(const std::array<int32_t, 10>& entries) { TypedField::get().save_cash_wishlist(entries); }
    void refresh_balance() { TypedField::get().refresh_cash_balance(); }
}
