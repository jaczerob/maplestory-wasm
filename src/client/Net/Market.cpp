#include "Market.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "TypedField.h"
#include "../Audio/Audio.h"
#include "../Gameplay/CashShop.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMTS.h"
#include <algorithm>
#include <limits>
#else
#include "OutPacket.h"
#include "Packets/MTSPackets.h"
#endif

namespace jrc::market
{
#ifdef KITTY_TYPED_GAME
    using game::ClientEnvelope;
    using game::TypedField;

    void enter() { TypedField::get().enter_market(); }
    void browse(int32_t category, int32_t page, const std::string& seller) { TypedField::get().search_market(category, page, seller); }
    void leave() { TypedField::get().leave_market(); }

    uint64_t list(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t quantity, int32_t price)
    {
        if (tab < InventoryType::EQUIP || tab > InventoryType::ETC || slot <= 0 || item_id <= 0 || quantity <= 0 ||
            price < MIN_PRICE)
            return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_list_market_item_tag;
        auto& item = cmd.body.list_market_item;
        item.has_source = true;
        item.source = game::wire_slot(tab, slot);
        item.item_id = item_id;
        item.quantity = quantity;
        item.price = price;
        return TypedField::get().market(cmd);
    }

    uint64_t cancel(int32_t listing_id)
    {
        if (listing_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_cancel_market_listing_tag;
        cmd.body.cancel_market_listing.listing_id = listing_id;
        return TypedField::get().market(cmd);
    }

    uint64_t buy(int32_t listing_id, int32_t price)
    {
        if (listing_id <= 0 || price <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_buy_market_listing_tag;
        cmd.body.buy_market_listing = {listing_id, price};
        return TypedField::get().market(cmd);
    }

    uint64_t claim(int32_t listing_id, int32_t item_id)
    {
        if (listing_id <= 0 || item_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_claim_market_item_tag;
        cmd.body.claim_market_item = {listing_id, item_id};
        return TypedField::get().market(cmd);
    }

    uint64_t add_to_cart(int32_t listing_id)
    {
        if (listing_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_add_to_market_cart_tag;
        cmd.body.add_to_market_cart.listing_id = listing_id;
        return TypedField::get().market(cmd);
    }

    uint64_t remove_from_cart(int32_t listing_id)
    {
        if (listing_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_remove_from_market_cart_tag;
        cmd.body.remove_from_market_cart.listing_id = listing_id;
        return TypedField::get().market(cmd);
    }

    std::string success_text(pb_size_t which_body)
    {
        switch (which_body) {
        case kitty_game_v1_ClientEnvelope_list_market_item_tag: return "Your item is listed for sale.";
        case kitty_game_v1_ClientEnvelope_cancel_market_listing_tag: return "Your listing was cancelled. Claim the item from Transfers.";
        case kitty_game_v1_ClientEnvelope_buy_market_listing_tag: return "You bought the item. Claim it from Transfers.";
        case kitty_game_v1_ClientEnvelope_claim_market_item_tag: return "The item was moved to your bag.";
        case kitty_game_v1_ClientEnvelope_add_to_market_cart_tag: return "The listing is in your cart.";
        case kitty_game_v1_ClientEnvelope_remove_from_market_cart_tag: return "The listing left your cart.";
        default: return "MTS listings loaded.";
        }
    }

    std::string refusal_text(pb_size_t which_body, kitty_game_v1_MarketRejection reason)
    {
        const bool action = which_body == kitty_game_v1_ClientEnvelope_list_market_item_tag ||
            which_body == kitty_game_v1_ClientEnvelope_cancel_market_listing_tag ||
            which_body == kitty_game_v1_ClientEnvelope_buy_market_listing_tag ||
            which_body == kitty_game_v1_ClientEnvelope_claim_market_item_tag ||
            which_body == kitty_game_v1_ClientEnvelope_add_to_market_cart_tag ||
            which_body == kitty_game_v1_ClientEnvelope_remove_from_market_cart_tag;
        if (!action) return "The Maple Trading System could not complete the request.";
        switch (reason) {
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_STALE_LISTING: return "That listing is no longer available.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_STALE_ITEM: return "That item has moved. Pick it again.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_NOT_ENOUGH_MESO: return "Listing an item costs 5000 mesos.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_NOT_ENOUGH_NX: return "You do not have enough NX Prepaid.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_INVENTORY_FULL: return "Make room in your inventory first.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_OPERATION_CONFLICT: return "That request conflicted with an earlier one.";
        case kitty_game_v1_MarketRejection_MARKET_REJECTION_UNAVAILABLE: return "The Maple Trading System is unavailable right now.";
        default: break;
        }
        switch (which_body) {
        case kitty_game_v1_ClientEnvelope_list_market_item_tag: return "That item cannot be listed.";
        case kitty_game_v1_ClientEnvelope_cancel_market_listing_tag: return "That listing cannot be cancelled.";
        case kitty_game_v1_ClientEnvelope_buy_market_listing_tag: return "That listing cannot be bought.";
        case kitty_game_v1_ClientEnvelope_add_to_market_cart_tag: return "Your cart is full, or that listing is yours.";
        case kitty_game_v1_ClientEnvelope_remove_from_market_cart_tag: return "That listing could not leave your cart.";
        default: return "That item cannot be claimed.";
        }
    }
#else
    void enter() { OutPacket(0x9C).dispatch(); }
    void browse(int32_t category, int32_t page, const std::string&) { MTSBrowsePacket(1, category, page).dispatch(); }
    void leave() { OutPacket(0x26).dispatch(); }
    uint64_t list(InventoryType::Id, int16_t, int32_t, int32_t, int32_t) { return 0; }
    uint64_t cancel(int32_t) { return 0; }
    uint64_t buy(int32_t, int32_t) { return 0; }
    uint64_t claim(int32_t, int32_t) { return 0; }
    uint64_t add_to_cart(int32_t) { return 0; }
    uint64_t remove_from_cart(int32_t) { return 0; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    // TypedLogin.cpp; its header needs the browser socket.
    bool random_operation_id(uint8_t* bytes);

    namespace
    {
        std::vector<MTSListing> listings(const kitty_game_v1_MarketListing* source, pb_size_t count)
        {
            std::vector<MTSListing> result;
            for (pb_size_t i = 0; i < count; ++i) {
                const auto& l = source[i];
                result.push_back({l.listing_id, l.item_id, l.quantity, l.fee, l.price, l.seller_name ? l.seller_name : ""});
            }
            return result;
        }

        // Inventory kinds follow the v83 types after EQUIPPED; UNSPECIFIED is the "All" category.
        int32_t category(kitty_game_v1_InventoryKind kind)
        {
            return kind == kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED ? 0 : static_cast<int32_t>(kind) - 1;
        }

        // No control bytes, as the wire's text rules require.
        bool plain(const std::string& text)
        {
            return std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < 32 || c == 127; });
        }
    }

    // The entry is recorded as pending, so a reply after CashShop's entry timeout still reaches market_result.
    void TypedField::enter_market()
    {
        if (!active_) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_enter_market_tag;
        if (const auto sequence = send(cmd)) market_[sequence] = cmd.which_body;
    }

    void TypedField::search_market(int32_t kind, int32_t page, const std::string& seller)
    {
        if (!active_ || kind < 0 || kind > 5 || page < 0 || page > 625 || seller.size() > market::MAX_SELLER ||
            !plain(seller))
            return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_search_market_tag;
        cmd.body.search_market.category = kind ? static_cast<kitty_game_v1_InventoryKind>(kind + 1) :
            kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED;
        cmd.body.search_market.page = static_cast<uint32_t>(page);
        cmd.body.search_market.seller_name = const_cast<char*>(seller.c_str());
        send(cmd);
    }

    void TypedField::leave_market()
    {
        if (!active_) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_leave_market_tag;
        send(cmd);
    }

    // List, buy and claim carry a fresh operation ID; none is retried.
    uint64_t TypedField::market(ClientEnvelope& cmd)
    {
        if (!active_) return 0;
        PB_BYTES_ARRAY_T(16) operation{};
        if (cmd.which_body == kitty_game_v1_ClientEnvelope_list_market_item_tag ||
            cmd.which_body == kitty_game_v1_ClientEnvelope_buy_market_listing_tag ||
            cmd.which_body == kitty_game_v1_ClientEnvelope_claim_market_item_tag)
        {
            operation.size = 16;
            if (!random_operation_id(operation.bytes)) return 0;
            cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
        }
        const auto sequence = send(cmd);
        if (sequence) market_[sequence] = cmd.which_body;
        return sequence;
    }

    // Presents a market result with the v83 SET_ITC, MTS_OPERATION and MTS_WALLET presenters; a listing
    // action's reply also reaches UIMTS::result.
    void TypedField::market_result(uint64_t request, const kitty_game_v1_MarketCommandResult& result)
    {
        pb_size_t body = 0;
        if (const auto pending = market_.find(request); pending != market_.end()) {
            body = pending->second;
            market_.erase(pending);
        }
        auto& shop = CashShop::get();
        const bool entry = body == kitty_game_v1_ClientEnvelope_enter_market_tag;
        if (entry && result.has_view && (!shop.trading || shop.state == CashShop::State::CLOSED)) {
            // The client gave up waiting and kept the field, but the server opened the market: leave it, so the
            // return snapshot resynchronizes both sides.
            leave_market();
            return;
        }
        if (!shop.trading) return;
        if (shop.state == CashShop::State::ENTERING) {
            if (!result.has_view) {
                shop.entry_rejected();
                return;
            }
            shop.opened();
            Stage::get().clear();
            UI::get().change_state(UI::CASHSHOP);
            UI::get().enable();
            Music("BgmUI.img/CashShop").play();
        }
        if (shop.state != CashShop::State::OPEN && shop.state != CashShop::State::EXITING) return;
        auto mts = UI::get().get_element<UIMTS>();
        const auto text = result.has_view ? market::success_text(body) : market::refusal_text(body, result.reason);
        shop.notify(text);
        if (result.has_view && mts) {
            const auto& view = result.view;
            mts->set_wallet(view.wallet.nx_prepaid, view.wallet.maple_points);
            const auto total = std::min<uint32_t>(view.total, std::numeric_limits<int32_t>::max());
            mts->set_page({static_cast<int32_t>(total), 1, category(view.category), static_cast<int32_t>(view.page),
                           listings(view.listings, view.listings_count)});
            mts->set_transfers(listings(view.transfers, view.transfers_count));
            mts->set_sales(listings(view.sales, view.sales_count));
            mts->set_cart(listings(view.cart, view.cart_count));
        }
        if (mts) mts->result(request, text, !result.has_view);
    }
}
#endif
