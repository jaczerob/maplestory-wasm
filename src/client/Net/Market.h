#pragma once

#include "../Character/Inventory/InventoryType.h"

#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_market.pb.h"
#endif

namespace jrc::market
{
    // Listing actions exist on the typed wire only; the v83 build hides them and its senders send nothing.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool ACTIONS = true;
#else
    inline constexpr bool ACTIONS = false;
#endif
    inline constexpr int32_t MIN_PRICE = 110;
    inline constexpr int32_t LISTING_FEE = 5000;
    inline constexpr size_t MAX_SELLER = 64;

    // NX a buyer pays on top of price (the server's v83 surcharge).
    inline int64_t fee(int32_t price) { return 100 + price / 10; }

    // Maple Trading System commands. Entry and pages answer with the market view, leaving with the field.
    void enter();
    // Requests a listing page; category 0 lists every kind, 1-5 name an inventory type. The typed build
    // filters by a seller-name substring.
    void browse(int32_t category, int32_t page, const std::string& seller = {});
    void leave();

    // Listing actions: the request sequence, zero when nothing was sent. Results reach UIMTS::result.
    // Lists the whole stack at a bag slot (EQUIP-ETC) for price NX.
    uint64_t list(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t quantity, int32_t price);
    uint64_t cancel(int32_t listing_id);
    uint64_t buy(int32_t listing_id, int32_t price);
    uint64_t claim(int32_t listing_id, int32_t item_id);
    // Cart actions carry no operation ID; repeating one leaves the same cart.
    uint64_t add_to_cart(int32_t listing_id);
    uint64_t remove_from_cart(int32_t listing_id);

#ifdef KITTY_TYPED_GAME
    // Player-facing result texts; which_body is a ClientEnvelope listing-action tag, 0 for entry and pages.
    std::string success_text(pb_size_t which_body);
    std::string refusal_text(pb_size_t which_body, kitty_game_v1_MarketRejection reason);
#endif
}
