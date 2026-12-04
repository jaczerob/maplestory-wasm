#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "field_trade.pb.h"

#include "../Character/Inventory/InventoryType.h"
#include "Login.h"

namespace jrc
{
    class Inventory;
}

namespace jrc::player_shop
{
    inline constexpr size_t MAX_TITLE = 40;
    // Player shop password and chat line byte limits.
    inline constexpr size_t MAX_PASSWORD = 20;
    inline constexpr size_t MAX_CHAT = 127;
    inline constexpr size_t MAX_LISTINGS = 16;
    // Wire limit for bundles and items per bundle.
    inline constexpr int32_t MAX_COUNT = 32767;

    // A store permit (514xxxx) sets up a player shop, a merchant permit (503xxxx) a hired merchant.
    bool permit(int32_t item_id);
    bool merchant_permit(int32_t item_id);

    struct Listing
    {
        int32_t item_id, per_bundle, bundles, price;
    };

    struct Visitor
    {
        int32_t id;
        std::string name;
        // Absent when the room carries no appearance.
        std::optional<LookEntry> look;
    };

    // One sale the owner's room reports, newest last.
    struct Sale
    {
        int32_t item_id, quantity, meso;
        std::string buyer;
    };

    // A participant's copy of PlayerShopRoom.
    struct Room
    {
        int32_t owner_id = 0;
        std::string owner_name, title;
        bool open = false, merchant = false;
        std::vector<Listing> listings;
        std::vector<Visitor> visitors;
        // A hired merchant's chat log for its owner: sender and text, oldest first.
        std::vector<std::pair<std::string, std::string>> messages;
        // The owner's copy only: sold items, and when a merchant opened (Unix ms, zero unknown).
        std::vector<Sale> sales;
        int64_t opened_unix_ms = 0;
    };

    Room room(const kitty_game_v1_PlayerShopRoom& wire);

    // Fredrick's copy of MerchantCollectionOpened: escrowed mesos and stacks (item ID, quantity).
    struct Collection
    {
        int32_t meso = 0;
        std::vector<std::pair<int32_t, int32_t>> items;
    };

    Collection collection(const kitty_game_v1_MerchantCollectionOpened& wire);

    // PlayerShopCommand senders, or MerchantCommand ones when merchant is set (create picks by permit): the request
    // sequence, zero when nothing was sent. Merchant create, open, buy, close and claim carry a fresh operation ID.
    // Results reach UIPlayerShop and UIMerchantCollection.
    uint64_t create(const std::string& title, int32_t permit_item_id, const std::string& password = {});
    uint64_t list_item(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t bundles, int32_t per_bundle,
        int32_t price, bool merchant = false);
    uint64_t open(bool merchant = false);
    uint64_t buy(uint32_t index, int32_t item_id, int32_t bundles, bool merchant = false);
    uint64_t leave(bool merchant = false);
    uint64_t close(bool merchant = false);
    uint64_t claim();
    // Owner only: re-enters the open merchant, asks for its last visitors, or whether a new one may be set up.
    uint64_t manage();
    uint64_t view_visitors();
    uint64_t check_permit();
    // Sends one chat line to the shop or merchant room the player is in.
    void say(const std::string& text);
    // Prints a shop chat line in the chat log.
    void chat_line(const std::string& sender, const std::string& text);

    // Sets up a shop from the permit: a merchant permit first checks that Fredrick holds nothing, then both ask for the
    // title (a player shop also for an optional password) and send create.
    void start(int32_t permit_item_id);
    // The owner clicked its own open merchant: re-enters it.
    void reenter_merchant();
    // Asks for a locked player shop's password, then visits.
    void prompt_password(int32_t owner_id);
    // The answer to start's permit check: an acceptance asks for the merchant's title.
    void permit_checked(bool accepted);
    // "Open for N min" since opened_unix_ms at now_unix_ms; empty when unknown or in the future.
    std::string open_time(int64_t opened_unix_ms, int64_t now_unix_ms);
    // The owner's sales log for its dialog: one "item xN for M mesos to buyer" line per sale.
    std::string sales_text(const Room& room);
    // "Recent visitors" text for an accepted view_visitors.
    std::string visitors_text(const kitty_game_v1_PlayerShopCommandResult& result);
    // Opens, refreshes or hides UIPlayerShop from PlayerShopChanged; own_id tells the owner from a visitor.
    void changed(const kitty_game_v1_PlayerShopChanged& change, const Inventory& inventory, int32_t own_id);
    // Opens Fredrick's UIMerchantCollection.
    void collection_opened(const kitty_game_v1_MerchantCollectionOpened& opened);

    // Player-facing text for a refused command (which_command is a PlayerShopCommand or MerchantCommand tag); channel
    // names where an OTHER_CHANNEL merchant is open.
    std::string refusal_text(pb_size_t which_command, kitty_game_v1_PlayerShopCommandStatus status, int32_t channel = 0);
    // opened: the merchant owner's last command opened the merchant, which then runs without its owner.
    std::string exit_text(bool owner, kitty_game_v1_PlayerShopExit exit, bool merchant = false, bool opened = false);
}
