#include "CashShopCommands.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../Gameplay/CashShop.h"
#else
#include "Packets/CashShopPackets.h"
#endif

namespace jrc::cash_shop
{
#ifdef KITTY_TYPED_GAME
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
    // The typed protocol has no wish list or balance query yet; every result carries the wallet.
    void save_wishlist(const std::array<int32_t, 10>&) { CashShop::get().failed("The Wish List is unavailable."); }
    void refresh_balance() { CashShop::get().failed("Balance refresh is unavailable."); }
#else
    void enter() { OutPacket(0x28).dispatch(); }
    void leave() { OutPacket(0x26).dispatch(); }
    void buy(int32_t sn, int32_t currency, uint8_t action, int32_t) { CashPurchasePacket(sn, currency, action).dispatch(); }

    void gift(int32_t sn, int32_t birthday, const std::string& recipient, const std::string& message, int32_t)
    {
        CashGiftPacket(sn, birthday, recipient, message).dispatch();
    }

    void move(int64_t id, InventoryType::Id type, bool to_locker) { CashMovePacket(id, type, to_locker).dispatch(); }
    void coupon(const std::string& code) { CashCouponPacket(code).dispatch(); }
    void expand(int32_t currency, uint8_t type) { CashExpandPacket(currency, type).dispatch(); }
    void save_wishlist(const std::array<int32_t, 10>& entries) { CashWishlistPacket(entries).dispatch(); }
    void refresh_balance() { OutPacket(0xE4).dispatch(); }
#endif
}
