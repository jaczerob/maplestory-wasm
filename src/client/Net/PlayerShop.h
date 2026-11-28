#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef KITTY_TYPED_GAME
#include "field_trade.pb.h"

#include "../Character/Inventory/InventoryType.h"
#endif

namespace jrc
{
    class Inventory;
}

namespace jrc::player_shop
{
    // Player shops exist on the typed wire only; the v83 build hides the permit's Set up action.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
    inline constexpr size_t MAX_TITLE = 40;
    inline constexpr size_t MAX_LISTINGS = 16;
    // Wire limit for bundles and items per bundle.
    inline constexpr int32_t MAX_COUNT = 32767;

    // A store permit (514xxxx) sets up a player shop.
    bool permit(int32_t item_id);

    struct Listing
    {
        int32_t item_id, per_bundle, bundles, price;
    };

    struct Visitor
    {
        int32_t id;
        std::string name;
    };

    // A participant's copy of PlayerShopRoom.
    struct Room
    {
        int32_t owner_id = 0;
        std::string owner_name, title;
        bool open = false;
        std::vector<Listing> listings;
        std::vector<Visitor> visitors;
    };

    Room room(const kitty_game_v1_PlayerShopRoom& wire);

    // PlayerShopCommand senders: the request sequence, zero when nothing was sent. Results reach UIPlayerShop.
    uint64_t create(const std::string& title, int32_t permit_item_id);
    uint64_t list_item(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t bundles, int32_t per_bundle,
        int32_t price);
    uint64_t open();
    uint64_t buy(uint32_t index, int32_t item_id, int32_t bundles);
    uint64_t leave();
    uint64_t close();

    // Asks for the shop's title, then sends create with the permit.
    void start(int32_t permit_item_id);
    // Opens, refreshes or hides UIPlayerShop from PlayerShopChanged; own_id tells the owner from a visitor.
    void changed(const kitty_game_v1_PlayerShopChanged& change, const Inventory& inventory, int32_t own_id);

    // Player-facing text for a refused command (which_command is a PlayerShopCommand tag).
    std::string refusal_text(pb_size_t which_command, kitty_game_v1_PlayerShopCommandStatus status);
    std::string exit_text(bool owner, kitty_game_v1_PlayerShopExit exit);
#else
    inline constexpr bool SUPPORTED = false;
    inline bool permit(int32_t) { return false; }
    inline void start(int32_t) {}
#endif
}
