#include "PlayerShop.h"
#include "TypedLogin.h"

#include "InventoryWire.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMerchantCollection.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIPlayerShop.h"
#include "../IO/UITypes/UIStatusBar.h"
#include "Messaging.h"
#include "MiniRoom.h"
#include "Appearance.h"
#include "../Data/ItemData.h"
#include "../IO/Components/PanelList.h"

#include <algorithm>
#include <utility>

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
        {
            const auto& v = wire.visitors[i];
            copy.visitors.push_back({v.character_id, str(v.name),
                v.has_appearance ? std::optional<LookEntry>(game::look_entry(v.appearance)) : std::nullopt});
        }
        for (pb_size_t i = 0; i < wire.messages_count; ++i)
            copy.messages.emplace_back(str(wire.messages[i].sender_name), str(wire.messages[i].text));
        for (pb_size_t i = 0; i < wire.sales_count; ++i)
        {
            const auto& s = wire.sales[i];
            copy.sales.push_back({s.item_id, s.quantity, s.meso, str(s.buyer_name)});
        }
        copy.opened_unix_ms = wire.opened_unix_ms;
        return copy;
    }

    std::string open_time(int64_t opened_unix_ms, int64_t now_unix_ms)
    {
        if (opened_unix_ms <= 0 || now_unix_ms < opened_unix_ms) return {};
        const int64_t minutes = (now_unix_ms - opened_unix_ms) / 60000, hours = minutes / 60;
        if (!minutes) return "Open for under a minute";
        return "Open for " + (hours ? std::to_string(hours) + " h " : std::string()) + std::to_string(minutes % 60) + " min";
    }

    std::string sales_text(const Room& room)
    {
        if (room.sales.empty()) return "No sales yet.";
        std::string text = "Sales:";
        for (const auto& sale : room.sales)
        {
            const auto& name = ItemData::get(sale.item_id).get_name();
            text += "\n" + (name.empty() ? "Item " + std::to_string(sale.item_id) : name) + " x" +
                std::to_string(sale.quantity) + " for " + PanelList::mesos(sale.meso) +
                (sale.buyer.empty() ? "" : " to " + sale.buyer);
        }
        return text;
    }

    Collection collection(const kitty_game_v1_MerchantCollectionOpened& wire)
    {
        Collection copy{wire.meso, {}};
        for (pb_size_t i = 0; i < wire.items_count; ++i) copy.items.emplace_back(wire.items[i].item_id, wire.items[i].quantity);
        return copy;
    }

    // The title is 1-40 printable ASCII bytes, as the text field accepts; only a player shop takes a password.
    uint64_t create(const std::string& title, int32_t permit_item_id, const std::string& password)
    {
        const bool merchant = merchant_permit(permit_item_id);
        if (title.empty() || title.size() > MAX_TITLE || !permit(permit_item_id) || password.size() > MAX_PASSWORD ||
            (merchant && !password.empty()) ||
            std::any_of(title.begin(), title.end(), [](unsigned char c) { return c < 32 || c > 126; }))
            return 0;
        return send(merchant, kitty_game_v1_PlayerShopCommand_create_tag, [&](auto& body) {
            body.create = {const_cast<char*>(title.c_str()), permit_item_id,
                password.empty() ? nullptr : const_cast<char*>(password.c_str())};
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

    uint64_t manage() { return send(true, kitty_game_v1_MerchantCommand_manage_tag); }

    uint64_t view_visitors() { return send(true, kitty_game_v1_MerchantCommand_view_visitors_tag); }

    uint64_t check_permit() { return send(true, kitty_game_v1_MerchantCommand_check_permit_tag); }

    void say(const std::string& text)
    {
        if (!text.empty() && text.size() <= MAX_CHAT) game::TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_PLAYER_SHOP);
    }

    void chat_line(const std::string& sender, const std::string& text)
    {
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline("[Shop] " + sender + ": " + text, UIChatbar::WHITE);
    }

    namespace
    {
        // The merchant permit whose check is pending; start sends one check at a time.
        int32_t checking_permit = 0;

        void ask_title(int32_t permit_item_id)
        {
            const bool merchant = merchant_permit(permit_item_id);
            const auto failed = [merchant] {
                messaging::show_status(Text::RED, std::string("The ") + noun(merchant) + " could not be set up.");
            };
            const auto title = std::string("Name your ") + noun(merchant) + ".";
            if (merchant)
                UI::get().emplace<UIEnterText>("Hired Merchant", title, [permit_item_id, failed](const std::string& name) {
                    if (!create(name, permit_item_id)) failed();
                }, MAX_TITLE, "Set up");
            else
                UI::get().emplace<UIEnterText>("Player Shop", title,
                    [permit_item_id, failed](const std::string& name, const std::string& password) {
                        if (!create(name, permit_item_id, password)) failed();
                    }, MAX_TITLE, UIEnterText::Secret{"Password (optional)", MAX_PASSWORD}, "Set up");
        }
    }

    void start(int32_t permit_item_id)
    {
        if (!merchant_permit(permit_item_id)) return ask_title(permit_item_id);
        checking_permit = check_permit() ? permit_item_id : 0;
        if (!checking_permit) messaging::show_status(Text::RED, "The merchant could not be set up.");
    }

    void permit_checked(bool accepted)
    {
        const int32_t permit_item_id = std::exchange(checking_permit, 0);
        if (accepted && permit_item_id) ask_title(permit_item_id);
    }

    void reenter_merchant()
    {
        if (!manage()) messaging::show_status(Text::RED, "You cannot enter your merchant right now.");
    }

    void prompt_password(int32_t owner_id)
    {
        UI::get().emplace<UIEnterText>("Password", "This shop is locked. Enter its password to visit.",
            [owner_id](const std::string& password) {
                if (!game::TypedField::get().visit_shop(owner_id, false, password))
                    messaging::show_status(Text::RED, mini_room::REFUSED);
            }, MAX_PASSWORD, "Visit", UIEnterText::Entry::PASSWORD);
    }

    std::string visitors_text(const kitty_game_v1_PlayerShopCommandResult& result)
    {
        if (!result.visitors_count) return "No one has visited your merchant yet.";
        std::string text = "Recent visitors:";
        for (pb_size_t i = 0; i < result.visitors_count; ++i)
        {
            const uint32_t minutes = result.visitors[i].duration_ms / 60000;
            text += "\n" + str(result.visitors[i].name) + " (" + (minutes ? std::to_string(minutes) + " min" : "under a minute") + ")";
        }
        return text;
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
            // An owner back inside its merchant reads the chat it missed.
            const bool owner = shown.owner_id == own_id;
            if (owner)
                for (const auto& [sender, text] : shown.messages) chat_line(sender, text);
            UI::get().emplace<UIPlayerShop>(inventory, std::move(shown), owner);
        }
    }

    void collection_opened(const kitty_game_v1_MerchantCollectionOpened& opened)
    {
        UI::get().emplace<UIMerchantCollection>(collection(opened));
    }

    std::string refusal_text(pb_size_t which_command, kitty_game_v1_PlayerShopCommandStatus status, int32_t channel)
    {
        const bool create = which_command == kitty_game_v1_PlayerShopCommand_create_tag;
        switch (status) {
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_WRONG_PASSWORD:
            return "The password is incorrect.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_MERCHANT_PENDING:
            return "Close your open merchant and collect your items from Fredrick first.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_OTHER_CHANNEL:
            return "Your merchant is open on channel " + std::to_string(channel) + ".";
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
        case kitty_game_v1_MerchantCommand_manage_tag: return "You cannot enter your merchant right now.";
        case kitty_game_v1_MerchantCommand_view_visitors_tag: return "The visitor list is not available.";
        case kitty_game_v1_MerchantCommand_check_permit_tag: return "The merchant could not be set up.";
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
        if (which == kitty_game_v1_MerchantCommand_create_tag || which == kitty_game_v1_MerchantCommand_open_tag ||
            which == kitty_game_v1_MerchantCommand_buy_tag || which == kitty_game_v1_MerchantCommand_close_tag ||
            which == kitty_game_v1_MerchantCommand_claim_tag) {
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
    // An accepted visitor list shows in a dialog and an accepted permit check asks for the merchant's title.
    void TypedField::shop_result(uint64_t request, kitty_game_v1_PlayerShopCommandStatus status,
        const kitty_game_v1_PlayerShopCommandResult* reply)
    {
        const auto pending = shop_.find(request);
        if (pending == shop_.end()) return;
        const auto command = pending->second;
        shop_.erase(pending);
        const bool accepted = status == kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED;
        const auto text = accepted ? std::string() : player_shop::refusal_text(command, status, reply ? reply->channel_id : 0);
        if (!accepted) messaging::show_status(Text::RED, text);
        if (command == kitty_game_v1_MerchantCommand_check_permit_tag) player_shop::permit_checked(accepted);
        if (accepted && reply && command == kitty_game_v1_MerchantCommand_view_visitors_tag)
            UI::get().emplace<UIOk>(player_shop::visitors_text(*reply), [] {}, "Hired Merchant");
        if (auto window = UI::get().get_element<UIPlayerShop>()) window->result(request, text);
        if (auto window = UI::get().get_element<UIMerchantCollection>()) window->result(request, text);
    }
}
