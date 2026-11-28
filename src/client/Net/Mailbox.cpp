#include "Mailbox.h"

#ifdef KITTY_TYPED_GAME
#include "InventoryWire.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMailbox.h"
#include "Handlers/MessagingHandlers.h"

#include <algorithm>
#include <climits>
#include <utility>

namespace jrc::mailbox
{
    namespace
    {
        using game::ClientEnvelope;

        uint64_t send(ClientEnvelope& cmd) { return game::TypedField::get().mail(cmd); }

        uint64_t parcel_command(pb_size_t which, int32_t parcel_id)
        {
            if (parcel_id <= 0) return 0;
            ClientEnvelope cmd{};
            cmd.which_body = which;
            if (which == kitty_game_v1_ClientEnvelope_claim_parcel_tag) cmd.body.claim_parcel.parcel_id = parcel_id;
            else if (which == kitty_game_v1_ClientEnvelope_return_parcel_tag) cmd.body.return_parcel.parcel_id = parcel_id;
            else cmd.body.delete_parcel.parcel_id = parcel_id;
            return send(cmd);
        }

        // No control bytes, as the wire's text rules require.
        bool plain(const std::string& text)
        {
            return std::none_of(text.begin(), text.end(), [](unsigned char c) { return c < 32 || c == 127; });
        }

        std::string str(const char* text) { return text ? text : ""; }
    }

    Box box(const kitty_game_v1_Mailbox& wire)
    {
        Box copy;
        for (pb_size_t i = 0; i < wire.parcels_count; ++i)
        {
            const auto& p = wire.parcels[i];
            copy.parcels.push_back({p.parcel_id, str(p.sender_name), p.meso, str(p.message), p.sent_unix_ms,
                p.has_item ? p.item.item_id : 0, p.has_item ? p.item.quantity : 0});
        }
        for (pb_size_t i = 0; i < wire.gifts_count; ++i)
        {
            const auto& g = wire.gifts[i];
            copy.gifts.push_back({g.item_id, g.quantity, str(g.gift_from), str(g.gift_message)});
        }
        return copy;
    }

    std::string recipient_name(const std::string& text)
    {
        const auto first = text.find_first_not_of(' ');
        return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(' ') - first + 1);
    }

    int64_t fee(int32_t meso)
    {
        constexpr std::pair<int32_t, double> RATES[] = {{100'000'000, 0.06}, {25'000'000, 0.05}, {10'000'000, 0.04},
            {5'000'000, 0.03}, {1'000'000, 0.018}, {100'000, 0.008}};
        for (const auto& [floor, rate] : RATES)
            if (meso >= floor) return static_cast<int32_t>(meso * rate) + DELIVERY_FEE;
        return DELIVERY_FEE;
    }

    uint64_t open()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_open_mailbox_tag;
        return send(cmd);
    }

    uint64_t send(const std::string& recipient, InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t quantity,
        int32_t meso, const std::string& message)
    {
        const auto name = recipient_name(recipient);
        const bool item = tab >= InventoryType::EQUIP && tab <= InventoryType::CASH;
        if (name.empty() || name.size() > MAX_NAME || !plain(name) || message.size() > MAX_MESSAGE || !plain(message) ||
            meso < 0 || meso + fee(meso) > INT32_MAX || (item ? slot <= 0 || item_id <= 0 || quantity <= 0 : meso == 0))
            return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_send_parcel_tag;
        auto& parcel = cmd.body.send_parcel;
        parcel.recipient_name = const_cast<char*>(name.c_str());
        parcel.message = const_cast<char*>(message.c_str());
        parcel.meso = meso;
        if (item)
        {
            parcel.has_source = true;
            parcel.source = game::wire_slot(tab, slot);
            parcel.item_id = item_id;
            parcel.quantity = quantity;
        }
        return send(cmd);
    }

    uint64_t claim(int32_t parcel_id) { return parcel_command(kitty_game_v1_ClientEnvelope_claim_parcel_tag, parcel_id); }

    uint64_t send_back(int32_t parcel_id)
    {
        return parcel_command(kitty_game_v1_ClientEnvelope_return_parcel_tag, parcel_id);
    }

    uint64_t discard(int32_t parcel_id)
    {
        return parcel_command(kitty_game_v1_ClientEnvelope_delete_parcel_tag, parcel_id);
    }

    void show(const Inventory& inventory)
    {
        UI::get().emplace<UIMailbox>(inventory);
        if (auto window = UI::get().get_element<UIMailbox>(); window && window->is_active()) window->reload();
    }

    void arrived(const kitty_game_v1_MailArrived& mail)
    {
        const bool gift = mail.which_mail == kitty_game_v1_MailArrived_gift_tag;
        if (!gift && mail.which_mail != kitty_game_v1_MailArrived_parcel_tag) return;
        const auto from = str(gift ? mail.mail.gift.gift_from : mail.mail.parcel.sender_name);
        messaging::show_status(Text::YELLOW, gift ? "A gift from " + from + " is waiting in your Cash Shop inventory." :
            "A package from " + from + " has arrived. Open the Mailbox to claim it.");
        if (auto window = UI::get().get_element<UIMailbox>(); window && window->is_active()) window->reload();
    }

    std::string success_text(pb_size_t which_body)
    {
        switch (which_body) {
        case kitty_game_v1_ClientEnvelope_send_parcel_tag: return "Your package was sent.";
        case kitty_game_v1_ClientEnvelope_claim_parcel_tag: return "You claimed the package.";
        case kitty_game_v1_ClientEnvelope_return_parcel_tag: return "The package was sent back.";
        case kitty_game_v1_ClientEnvelope_delete_parcel_tag: return "The package was deleted.";
        default: return {};
        }
    }

    std::string refusal_text(pb_size_t which_body, kitty_game_v1_MailRejection reason)
    {
        const bool sending = which_body == kitty_game_v1_ClientEnvelope_send_parcel_tag;
        switch (reason) {
        case kitty_game_v1_MailRejection_MAIL_REJECTION_NOT_ENOUGH_MESO: return "You do not have enough mesos.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_NO_SPACE: return "Make room in your inventory first.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_RECIPIENT_UNAVAILABLE:
            return sending ? "That character cannot receive packages." : "The sender can no longer receive packages.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_PARCEL_UNAVAILABLE: return "That package is no longer in your mailbox.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_STALE_ITEM: return "That item has moved. Pick it again.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_OPERATION_CONFLICT: return "That request conflicted with an earlier one.";
        case kitty_game_v1_MailRejection_MAIL_REJECTION_UNAVAILABLE: return "The mailbox is unavailable right now.";
        default: break;
        }
        switch (which_body) {
        case kitty_game_v1_ClientEnvelope_send_parcel_tag: return "That package cannot be sent.";
        case kitty_game_v1_ClientEnvelope_claim_parcel_tag: return "That package cannot be claimed.";
        case kitty_game_v1_ClientEnvelope_return_parcel_tag: return "That package cannot be sent back.";
        case kitty_game_v1_ClientEnvelope_delete_parcel_tag: return "That package cannot be deleted.";
        default: return "The mailbox cannot be opened right now.";
        }
    }
}

namespace jrc::game
{
    // TypedLogin.cpp; its header needs the browser socket.
    bool random_operation_id(uint8_t* bytes);

    // Every mail command but OpenMailbox carries a fresh operation ID; none is retried.
    uint64_t TypedField::mail(ClientEnvelope& cmd)
    {
        if (!active_) return 0;
        PB_BYTES_ARRAY_T(16) operation{};
        if (cmd.which_body != kitty_game_v1_ClientEnvelope_open_mailbox_tag)
        {
            operation.size = 16;
            if (!random_operation_id(operation.bytes)) return 0;
            cmd.operation_id = reinterpret_cast<pb_bytes_array_t*>(&operation);
        }
        const auto sequence = send(cmd);
        if (sequence) mail_[sequence] = cmd.which_body;
        return sequence;
    }

    // An accepted reply replaces the window's mailbox; each result prints its text, red for a refusal.
    void TypedField::mail_result(uint64_t request, kitty_game_v1_MailRejection reason, const kitty_game_v1_Mailbox* box)
    {
        const auto pending = mail_.find(request);
        if (pending == mail_.end()) return;
        const auto body = pending->second;
        mail_.erase(pending);
        const bool accepted = reason == kitty_game_v1_MailRejection_MAIL_REJECTION_UNSPECIFIED && box;
        const auto text = accepted ? mailbox::success_text(body) : mailbox::refusal_text(body, reason);
        if (!text.empty()) messaging::show_status(accepted ? Text::WHITE : Text::RED, text);
        auto window = UI::get().get_element<UIMailbox>();
        if (!window) return;
        if (accepted) window->set_box(mailbox::box(*box));
        window->result(request, text, !accepted);
    }
}
#endif
