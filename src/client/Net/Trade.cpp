#include "Trade.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UITrade.h"
#include "Handlers/MessagingHandlers.h"

#include <algorithm>
#include <cctype>

namespace jrc::trade
{
    namespace
    {
        // The last invitation prompted, so a repeated section does not prompt again.
        uint64_t prompted = 0;

        uint64_t send(kitty_game_v1_TradeCommand command) { return game::TypedField::get().trade(command); }
    }

    uint64_t invite(const std::string& name)
    {
        if (name.empty() || name.size() > 13 || std::any_of(name.begin(), name.end(), [](unsigned char c) { return std::iscntrl(c); }))
            return 0;
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_invite_tag;
        command.command.invite.name = const_cast<char*>(name.c_str());
        return send(command);
    }

    uint64_t answer(int32_t inviter_id, uint64_t invitation_id, bool accept)
    {
        if (inviter_id <= 0 || invitation_id == 0) return 0;
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_answer_tag;
        command.command.answer = {inviter_id, invitation_id, accept};
        return send(command);
    }

    uint64_t offer_item(InventoryType::Id tab, int16_t slot, int32_t item_id)
    {
        if (tab < InventoryType::EQUIP || tab > InventoryType::CASH || slot <= 0 || item_id <= 0) return 0;
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_offer_item_tag;
        command.command.offer_item = {true, game::wire_slot(tab, slot), item_id};
        return send(command);
    }

    uint64_t offer_meso(int32_t amount)
    {
        if (amount <= 0) return 0;
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_offer_meso_tag;
        command.command.offer_meso.amount = amount;
        return send(command);
    }

    uint64_t confirm()
    {
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_confirm_tag;
        return send(command);
    }

    uint64_t cancel()
    {
        kitty_game_v1_TradeCommand command{};
        command.which_command = kitty_game_v1_TradeCommand_cancel_tag;
        return send(command);
    }

    void sync(const Inventory& inventory)
    {
        const auto& trade = game::SocialState::get().trade();
        if (trade.has_invite && trade.invite.invitation_id != prompted)
        {
            prompted = trade.invite.invitation_id;
            const auto inviter = trade.invite.inviter_id;
            const auto invitation = trade.invite.invitation_id;
            const std::string name = trade.invite.inviter_name ? trade.invite.inviter_name : "Someone";
            UI::get().emplace<UIYesNo>(name + " wants to trade with you.", [inviter, invitation](bool yes) {
                answer(inviter, invitation, yes);
            }, "Accept", "Decline", "Trade");
        }
        auto window = UI::get().get_element<UITrade>();
        if (trade.has_room && !(window && window->is_active())) UI::get().emplace<UITrade>(inventory);
        else if (!trade.has_room && window) window->hide();
    }

    std::string refusal_text(pb_size_t which_command, kitty_game_v1_TradeCommandStatus status)
    {
        switch (status) {
        case kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_STALE_ITEM:
            return "That item has moved. Pick it again.";
        case kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_OPERATION_CONFLICT:
            return "That confirmation conflicted with an earlier one.";
        default:
            break;
        }
        switch (which_command) {
        case kitty_game_v1_TradeCommand_invite_tag: return "That character cannot trade right now.";
        case kitty_game_v1_TradeCommand_answer_tag: return "That trade invitation is no longer open.";
        case kitty_game_v1_TradeCommand_offer_item_tag: return "That item cannot be offered.";
        case kitty_game_v1_TradeCommand_offer_meso_tag: return "Those mesos cannot be offered.";
        case kitty_game_v1_TradeCommand_confirm_tag: return "The trade cannot be confirmed yet.";
        default: return "The trade could not be cancelled.";
        }
    }

    std::string notice_text(kitty_game_v1_TradeNoticeKind kind)
    {
        switch (kind) {
        case kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_COMPLETED: return "The trade is complete.";
        case kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_CANCELLED: return "The trade was cancelled.";
        case kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_DECLINED: return "Your trade invitation was declined.";
        default: return "The trade failed. Both offers were returned.";
        }
    }
}

namespace jrc::game
{
    // TypedLogin.cpp; its header needs the browser socket.
    bool random_operation_id(uint8_t* bytes);

    // Confirm carries a fresh operation ID; every other trade command forbids one.
    uint64_t TypedField::trade(kitty_game_v1_TradeCommand& command)
    {
        if (!active_) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_trade_command_tag;
        cmd.body.trade_command = command;
        PB_BYTES_ARRAY_T(16) operation{};
        if (command.which_command == kitty_game_v1_TradeCommand_confirm_tag) {
            operation.size = 16;
            if (!random_operation_id(operation.bytes)) return 0;
            cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
        }
        const auto sequence = send(cmd);
        if (sequence) trade_[sequence] = command.which_command;
        return sequence;
    }

    // A refusal prints a red status line; the open window also learns the outcome of its own command.
    void TypedField::trade_result(uint64_t request, kitty_game_v1_TradeCommandStatus status)
    {
        const auto pending = trade_.find(request);
        if (pending == trade_.end()) return;
        const auto command = pending->second;
        trade_.erase(pending);
        const bool accepted = status == kitty_game_v1_TradeCommandStatus_TRADE_COMMAND_STATUS_ACCEPTED;
        const auto text = accepted ? std::string() : trade::refusal_text(command, status);
        if (!accepted) messaging::show_status(Text::RED, text);
        if (auto window = UI::get().get_element<UITrade>()) window->result(request, text);
    }

    // Every outcome is a status line, red for a failure; a decline also shows in the window, which stays open.
    void TypedField::trade_notice(kitty_game_v1_TradeNoticeKind kind)
    {
        const auto text = trade::notice_text(kind);
        const bool failed = kind != kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_COMPLETED &&
            kind != kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_CANCELLED &&
            kind != kitty_game_v1_TradeNoticeKind_TRADE_NOTICE_KIND_DECLINED;
        messaging::show_status(failed ? Text::RED : Text::WHITE, text);
        if (auto window = UI::get().get_element<UITrade>()) window->notice(text);
    }
}
#endif
