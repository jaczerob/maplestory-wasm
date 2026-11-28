#pragma once
#include <cstdint>
#include <string>
#include <vector>

#ifdef KITTY_TYPED_GAME
#include "owner_mail.pb.h"

#include "../Character/Inventory/InventoryType.h"
#endif

namespace jrc
{
    class Inventory;
}

namespace jrc::mailbox
{
    // Duey mail exists on the typed wire only; the v83 build hides the Mailbox tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
    inline constexpr size_t MAX_NAME = 13;
    inline constexpr size_t MAX_MESSAGE = 200;
    inline constexpr int32_t DELIVERY_FEE = 5000;

    // A pending parcel; item_id 0 is a meso-only parcel.
    struct Parcel
    {
        int32_t id = 0;
        std::string sender;
        int32_t meso = 0;
        std::string message;
        int64_t sent_ms = 0;
        int32_t item_id = 0, quantity = 0;
    };

    // A received Cash Shop gift still in the Cash Inventory.
    struct Gift
    {
        int32_t item_id = 0, quantity = 0;
        std::string from, message;
    };

    struct Box
    {
        std::vector<Parcel> parcels;
        std::vector<Gift> gifts;
    };

    Box box(const kitty_game_v1_Mailbox& wire);
    // The recipient as sent: the typed name without surrounding spaces.
    std::string recipient_name(const std::string& text);
    // What sending meso costs beyond the meso: the trade fee (the server's TradeFee) plus the delivery fee.
    int64_t fee(int32_t meso);

    // Mail command senders: the request sequence, zero when nothing was sent. Results reach UIMailbox.
    uint64_t open();
    // A tab outside EQUIP-CASH sends meso only; the recipient is trimmed.
    uint64_t send(const std::string& recipient, InventoryType::Id tab, int16_t slot, int32_t item_id, int32_t quantity,
        int32_t meso, const std::string& message);
    uint64_t claim(int32_t parcel_id);
    uint64_t send_back(int32_t parcel_id);
    uint64_t discard(int32_t parcel_id);

    // Shows UIMailbox over the owner's bag and reads the mailbox.
    void show(const Inventory& inventory);
    // Announces new mail; an open mailbox reloads.
    void arrived(const kitty_game_v1_MailArrived& mail);

    // Player-facing result texts (which_body is a ClientEnvelope mail tag); an empty text presents nothing.
    std::string success_text(pb_size_t which_body);
    std::string refusal_text(pb_size_t which_body, kitty_game_v1_MailRejection reason);
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
