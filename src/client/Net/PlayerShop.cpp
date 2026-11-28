#include "PlayerShop.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMerchantCollection.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIPlayerShop.h"
#include "Handlers/MessagingHandlers.h"

#include <algorithm>

namespace jrc::player_shop
{
    // The builders name PlayerShopCommand tags for both commands.
    static_assert(kitty_game_v1_PlayerShopCommand_create_tag == kitty_game_v1_MerchantCommand_create_tag &&
        kitty_game_v1_PlayerShopCommand_list_item_tag == kitty_game_v1_MerchantCommand_list_item_tag &&
        kitty_game_v1_PlayerShopCommand_open_tag == kitty_game_v1_MerchantCommand_open_tag &&
        kitty_game_v1_PlayerShopCommand_visit_tag == kitty_game_v1_MerchantCommand_visit_tag &&
        kitty_game_v1_PlayerShopCommand_buy_tag == kitty_game_v1_MerchantCommand_buy_tag &&
        kitty_game_v1_PlayerShopCommand_leave_tag == kitty_game_v1_MerchantCommand_leave_tag &&
        kitty_game_v1_PlayerShopCommand_close_tag == kitty_game_v1_MerchantCommand_close_tag);

    namespace
    {
        // Sends command which with its body filled by fill, as a merchant or a player shop command.
        template <typename Fill>
        uint64_t send(bool merchant, pb_size_t which, Fill fill)
        {
            auto& field = game::TypedField::get();
            if (merchant)
            {
                kitty_game_v1_MerchantCommand command{};
                command.which_command = which;
                fill(command.command);
                return field.merchant(command);
            }
            kitty_game_v1_PlayerShopCommand command{};
            command.which_command = which;
            fill(command.command);
            return field.player_shop(command);
        }

        uint64_t send(bool merchant, pb_size_t which)
        {
            return send(merchant, which, [](auto&) {});
        }

        bool count(int32_t value) { return value > 0 && value <= MAX_COUNT; }

        std::string str(const char* text) { return text ? text : ""; }

        const char* noun(bool merchant) { return merchant ? "merchant" : "shop"; }
    }

    bool permit(int32_t item_id) { return item_id / 10000 == 514 || merchant_permit(item_id); }

    bool merchant_permit(int32_t item_id) { return item_id / 10000 == 503; }

    Room room(const kitty_game_v1_PlayerShopRoom& wire)
    {
        Room copy{wire.owner_id, str(wire.owner_name), str(wire.title), wire.open,
            wire.kind == kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT, {}, {}};
        for (pb_size_t i = 0; i < wire.listings_count; ++i)
        {
            const auto& l = wire.listings[i];
            copy.listings.push_back({l.item_id, l.per_bundle, l.bundles, l.price});
        }
        for (pb_size_t i = 0; i < wire.visitors_count; ++i)
            copy.visitors.push_back({wire.visitors[i].character_id, str(wire.visitors[i].name)});
        return copy;
    }

    Collection collection(const kitty_game_v1_MerchantCollectionOpened& wire)
    {
        Collection copy{wire.meso, {}};
        for (pb_size_t i = 0; i < wire.items_count; ++i) copy.items.emplace_back(wire.items[i].item_id, wire.items[i].quantity);
        return copy;
    }

    // The title is 1-40 printable ASCII bytes, as the text field accepts.
    uint64_t create(const std::string& title, int32_t permit_item_id)
    {
        if (title.empty() || title.size() > MAX_TITLE || !permit(permit_item_id) ||
            std::any_of(title.begin(), title.end(), [](unsigned char c) { return c < 32 || c > 126; }))
            return 0;
        return send(merchant_permit(permit_item_id), kitty_game_v1_PlayerShopCommand_create_tag, [&](auto& body) {
            body.create = {const_cast<char*>(title.c_str()), permit_item_id};
        });
    }

    uint64_t list_item(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t bundles, int32_t per_bundle,
        int32_t price, bool merchant)
    {
        if (tab < InventoryType::EQUIP || tab > InventoryType::CASH || slot <= 0 || item_id <= 0 || !count(bundles) ||
            !count(per_bundle) || price <= 0)
            return 0;
        return send(merchant, kitty_game_v1_PlayerShopCommand_list_item_tag, [&](auto& body) {
            body.list_item = {true, game::wire_slot(tab, slot), item_id, bundles, per_bundle, price};
        });
    }

    uint64_t open(bool merchant) { return send(merchant, kitty_game_v1_PlayerShopCommand_open_tag); }

    uint64_t buy(uint32_t index, int32_t item_id, int32_t bundles, bool merchant)
    {
        if (index >= MAX_LISTINGS || item_id <= 0 || !count(bundles)) return 0;
        return send(merchant, kitty_game_v1_PlayerShopCommand_buy_tag, [&](auto& body) { body.buy = {index, item_id, bundles}; });
    }

    uint64_t leave(bool merchant) { return send(merchant, kitty_game_v1_PlayerShopCommand_leave_tag); }

    uint64_t close(bool merchant) { return send(merchant, kitty_game_v1_PlayerShopCommand_close_tag); }

    uint64_t claim() { return send(true, kitty_game_v1_MerchantCommand_claim_tag); }

    void start(int32_t permit_item_id)
    {
        const bool merchant = merchant_permit(permit_item_id);
        UI::get().emplace<UIEnterText>(merchant ? "Hired Merchant" : "Player Shop",
            std::string("Name your ") + noun(merchant) + ".", [permit_item_id, merchant](const std::string& title) {
                if (!create(title, permit_item_id))
                    messaging::show_status(Text::RED, std::string("The ") + noun(merchant) + " could not be set up.");
            }, MAX_TITLE, "Set up");
    }

    void confirm_close_merchant()
    {
        UI::get().emplace<UIYesNo>("Close your merchant? Its unsold items and mesos go to Fredrick.", [](bool yes) {
            if (yes && !close(true)) messaging::show_status(Text::RED, "The merchant could not be closed.");
        }, "Close", "Keep open", "Hired Merchant");
    }

    void changed(const kitty_game_v1_PlayerShopChanged& change, const Inventory& inventory, int32_t own_id)
    {
        auto window = UI::get().get_element<UIPlayerShop>();
        if (!change.has_room)
        {
            if (!window) return;
            messaging::show_status(Text::WHITE, window->exit_text(change.exited));
            if (window->is_active()) window->hide();
            return;
        }
        if (change.room.kind != kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP &&
            change.room.kind != kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT)
            return;
        auto shown = room(change.room);
        if (window && window->is_active()) window->set_room(std::move(shown));
        else
        {
            const bool owner = shown.owner_id == own_id;
            UI::get().emplace<UIPlayerShop>(inventory, std::move(shown), owner);
        }
    }

    void collection_opened(const kitty_game_v1_MerchantCollectionOpened& opened)
    {
        UI::get().emplace<UIMerchantCollection>(collection(opened));
    }

    std::string refusal_text(pb_size_t which_command, kitty_game_v1_PlayerShopCommandStatus status)
    {
        const bool create = which_command == kitty_game_v1_PlayerShopCommand_create_tag;
        switch (status) {
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ALLOWED:
            return "You cannot set up a shop here.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ROOM_UNAVAILABLE:
            return create ? "You cannot set up a shop here." : "That shop has closed.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_STALE_ITEM:
            return which_command == kitty_game_v1_PlayerShopCommand_buy_tag ? "That listing changed. Pick it again." :
                "That item has moved. Pick it again.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_NOT_ENOUGH_MESO:
            return "You do not have enough mesos.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_INVENTORY_FULL:
            return "Make room in your inventory first.";
        default:
            break;
        }
        switch (which_command) {
        case kitty_game_v1_PlayerShopCommand_create_tag: return "You cannot set up a shop right now.";
        case kitty_game_v1_PlayerShopCommand_list_item_tag: return "That item cannot be listed.";
        case kitty_game_v1_PlayerShopCommand_open_tag: return "The shop cannot be opened.";
        case kitty_game_v1_PlayerShopCommand_buy_tag: return "That item cannot be bought.";
        case kitty_game_v1_PlayerShopCommand_leave_tag: return "You cannot leave the shop right now.";
        case kitty_game_v1_MerchantCommand_claim_tag: return "Fredrick could not hand over your items. Make room in your inventory.";
        default: return "The shop could not be closed.";
        }
    }

    std::string exit_text(bool owner, kitty_game_v1_PlayerShopExit exit, bool merchant, bool opened)
    {
        const bool left = exit == kitty_game_v1_PlayerShopExit_PLAYER_SHOP_EXIT_LEFT;
        const std::string kind = noun(merchant);
        if (owner && merchant && opened && left) return "Your merchant is open.";
        if (owner) return left ? "You closed your " + kind + "." : "Your " + kind + " sold out and closed.";
        return left ? "You left the " + kind + "." : "The " + kind + " has closed.";
    }
}

namespace jrc::game
{
    // TypedLogin.cpp; its header needs the browser socket.
    bool random_operation_id(uint8_t* bytes);

    // Player shop commands carry no operation ID and are never retried.
    uint64_t TypedField::player_shop(kitty_game_v1_PlayerShopCommand& command)
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_player_shop_command_tag;
        cmd.body.player_shop_command = command;
        return send_shop(cmd, command.which_command);
    }

    // Merchant commands that commit through world escrow carry a fresh operation ID; none is retried.
    uint64_t TypedField::merchant(kitty_game_v1_MerchantCommand& command)
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_merchant_command_tag;
        cmd.body.merchant_command = command;
        const auto which = command.which_command;
        PB_BYTES_ARRAY_T(16) operation{};
        if (which != kitty_game_v1_MerchantCommand_list_item_tag && which != kitty_game_v1_MerchantCommand_visit_tag &&
            which != kitty_game_v1_MerchantCommand_leave_tag) {
            operation.size = 16;
            if (!active_ || !random_operation_id(operation.bytes)) return 0;
            cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
        }
        return send_shop(cmd, which);
    }

    uint64_t TypedField::send_shop(ClientEnvelope& cmd, pb_size_t command)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) shop_[sequence] = command;
        return sequence;
    }

    // A refusal prints a red status line; the room and Fredrick's windows also learn the outcome of their own command.
    void TypedField::shop_result(uint64_t request, kitty_game_v1_PlayerShopCommandStatus status)
    {
        const auto pending = shop_.find(request);
        if (pending == shop_.end()) return;
        const auto command = pending->second;
        shop_.erase(pending);
        const bool accepted = status == kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED;
        const auto text = accepted ? std::string() : player_shop::refusal_text(command, status);
        if (!accepted) messaging::show_status(Text::RED, text);
        if (auto window = UI::get().get_element<UIPlayerShop>()) window->result(request, text);
        if (auto window = UI::get().get_element<UIMerchantCollection>()) window->result(request, text);
    }
}
#endif
