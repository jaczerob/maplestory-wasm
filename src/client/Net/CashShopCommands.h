#pragma once
#include "../Character/Inventory/InventoryType.h"

#include <array>
#include <cstdint>
#include <string>

namespace jrc::cash_shop
{
    // Cash Shop commands; currency is the v83 selector (1 NX Credit, 2 Maple Points, 4 NX Prepaid).
    void enter();
    void leave();
    void buy(int32_t sn, int32_t currency, uint8_t action, int32_t price);
    void gift(int32_t sn, int32_t birthday, const std::string& recipient, const std::string& message, int32_t price);
    // id is the Cash Inventory identifier of the locker or bag item.
    void move(int64_t id, InventoryType::Id type, bool to_locker);
    void save_wishlist(const std::array<int32_t, 10>& entries);
    void coupon(const std::string& code);
    // type 0 expands storage, 1-4 an inventory tab, by four slots.
    void expand(int32_t currency, uint8_t type);
    void refresh_balance();
}
