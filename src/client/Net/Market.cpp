#include "Market.h"

#ifdef KITTY_TYPED_GAME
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
    using game::TypedField;

    void enter() { TypedField::get().enter_market(); }
    void browse(int32_t category, int32_t page) { TypedField::get().search_market(category, page); }
    void leave() { TypedField::get().leave_market(); }
#else
    void enter() { OutPacket(0x9C).dispatch(); }
    void browse(int32_t category, int32_t page) { MTSBrowsePacket(1, category, page).dispatch(); }
    void leave() { OutPacket(0x26).dispatch(); }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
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
    }

    void TypedField::enter_market()
    {
        if (!active_) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_enter_market_tag;
        send(cmd);
    }

    void TypedField::search_market(int32_t kind, int32_t page)
    {
        if (!active_ || kind < 0 || kind > 5 || page < 0 || page > 625) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_search_market_tag;
        cmd.body.search_market.category = kind ? static_cast<kitty_game_v1_InventoryKind>(kind + 1) :
            kitty_game_v1_InventoryKind_INVENTORY_KIND_UNSPECIFIED;
        cmd.body.search_market.page = static_cast<uint32_t>(page);
        send(cmd);
    }

    void TypedField::leave_market()
    {
        if (!active_) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_leave_market_tag;
        send(cmd);
    }

    // Presents a market result with the v83 SET_ITC, MTS_OPERATION and MTS_WALLET presenters.
    void TypedField::market_result(const kitty_game_v1_MarketCommandResult& result)
    {
        auto& shop = CashShop::get();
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
        if (!result.has_view) {
            shop.notify("The Maple Trading System could not complete the request.");
            return;
        }
        const auto& view = result.view;
        if (auto mts = UI::get().get_element<UIMTS>()) {
            mts->set_wallet(view.wallet.nx_prepaid, view.wallet.maple_points);
            const auto total = std::min<uint32_t>(view.total, std::numeric_limits<int32_t>::max());
            mts->set_page({static_cast<int32_t>(total), 1, category(view.category), static_cast<int32_t>(view.page),
                           listings(view.listings, view.listings_count)});
            mts->set_transfers(listings(view.transfers, view.transfers_count));
            mts->set_sales(listings(view.sales, view.sales_count));
        }
        shop.notify("MTS listings loaded.");
    }
}
#endif
