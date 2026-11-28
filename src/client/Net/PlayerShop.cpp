#include "PlayerShop.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIPlayerShop.h"
#include "Handlers/MessagingHandlers.h"

#include <algorithm>

namespace jrc::player_shop
{
    namespace
    {
        uint64_t send(kitty_game_v1_PlayerShopCommand command) { return game::TypedField::get().player_shop(command); }

        uint64_t send(pb_size_t which)
        {
            kitty_game_v1_PlayerShopCommand command{};
            command.which_command = which;
            return send(command);
        }

        bool count(int32_t value) { return value > 0 && value <= MAX_COUNT; }

        std::string str(const char* text) { return text ? text : ""; }
    }

    bool permit(int32_t item_id) { return item_id / 10000 == 514; }

    Room room(const kitty_game_v1_PlayerShopRoom& wire)
    {
        Room copy{wire.owner_id, str(wire.owner_name), str(wire.title), wire.open, {}, {}};
        for (pb_size_t i = 0; i < wire.listings_count; ++i)
        {
            const auto& l = wire.listings[i];
            copy.listings.push_back({l.item_id, l.per_bundle, l.bundles, l.price});
        }
        for (pb_size_t i = 0; i < wire.visitors_count; ++i)
            copy.visitors.push_back({wire.visitors[i].character_id, str(wire.visitors[i].name)});
        return copy;
    }

    // The title is 1-40 printable ASCII bytes, as the text field accepts.
    uint64_t create(const std::string& title, int32_t permit_item_id)
    {
        if (title.empty() || title.size() > MAX_TITLE || !permit(permit_item_id) ||
            std::any_of(title.begin(), title.end(), [](unsigned char c) { return c < 32 || c > 126; }))
            return 0;
        kitty_game_v1_PlayerShopCommand command{};
        command.which_command = kitty_game_v1_PlayerShopCommand_create_tag;
        command.command.create = {const_cast<char*>(title.c_str()), permit_item_id};
        return send(command);
    }

    uint64_t list_item(InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t bundles, int32_t per_bundle,
        int32_t price)
    {
        if (tab < InventoryType::EQUIP || tab > InventoryType::CASH || slot <= 0 || item_id <= 0 || !count(bundles) ||
            !count(per_bundle) || price <= 0)
            return 0;
        kitty_game_v1_PlayerShopCommand command{};
        command.which_command = kitty_game_v1_PlayerShopCommand_list_item_tag;
        command.command.list_item = {true, game::wire_slot(tab, slot), item_id, bundles, per_bundle, price};
        return send(command);
    }

    uint64_t open() { return send(kitty_game_v1_PlayerShopCommand_open_tag); }

    uint64_t buy(uint32_t index, int32_t item_id, int32_t bundles)
    {
        if (index >= MAX_LISTINGS || item_id <= 0 || !count(bundles)) return 0;
        kitty_game_v1_PlayerShopCommand command{};
        command.which_command = kitty_game_v1_PlayerShopCommand_buy_tag;
        command.command.buy = {index, item_id, bundles};
        return send(command);
    }

    uint64_t leave() { return send(kitty_game_v1_PlayerShopCommand_leave_tag); }

    uint64_t close() { return send(kitty_game_v1_PlayerShopCommand_close_tag); }

    void start(int32_t permit_item_id)
    {
        UI::get().emplace<UIEnterText>("Player Shop", "Name your shop.", [permit_item_id](const std::string& title) {
            if (!create(title, permit_item_id)) messaging::show_status(Text::RED, "The shop could not be set up.");
        }, MAX_TITLE, "Set up");
    }

    void changed(const kitty_game_v1_PlayerShopChanged& change, const Inventory& inventory, int32_t own_id)
    {
        auto window = UI::get().get_element<UIPlayerShop>();
        if (!change.has_room)
        {
            if (!window) return;
            messaging::show_status(Text::WHITE, exit_text(window->is_owner(), change.exited));
            if (window->is_active()) window->hide();
            return;
        }
        // Hired merchant rooms are U01.13.
        if (change.room.kind != kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP) return;
        auto shown = room(change.room);
        if (window && window->is_active()) window->set_room(std::move(shown));
        else
        {
            const bool owner = shown.owner_id == own_id;
            UI::get().emplace<UIPlayerShop>(inventory, std::move(shown), owner);
        }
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
        default: return "The shop could not be closed.";
        }
    }

    std::string exit_text(bool owner, kitty_game_v1_PlayerShopExit exit)
    {
        const bool left = exit == kitty_game_v1_PlayerShopExit_PLAYER_SHOP_EXIT_LEFT;
        if (owner) return left ? "You closed your shop." : "Your shop sold out and closed.";
        return left ? "You left the shop." : "The shop has closed.";
    }
}

namespace jrc::game
{
    // Player shop commands carry no operation ID and are never retried.
    uint64_t TypedField::player_shop(kitty_game_v1_PlayerShopCommand& command)
    {
        if (!active_) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_player_shop_command_tag;
        cmd.body.player_shop_command = command;
        const auto sequence = send(cmd);
        if (sequence) shop_[sequence] = command.which_command;
        return sequence;
    }

    // A refusal prints a red status line; the room window also learns the outcome of its own command.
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
    }
}
#endif
