#pragma once
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_trade.pb.h"

#include "../Character/Inventory/InventoryType.h"
#endif

namespace jrc
{
    class Inventory;
}

namespace jrc::trade
{
    // Trades exist on the typed wire only; the v83 build hides the player menu's Trade entry.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
    // Stacks per side in one trade window.
    inline constexpr int32_t MAX_ITEMS = 9;

    // TradeCommand senders: the request sequence, zero when nothing was sent. TradeCommandResult refusals
    // print a red status line and reach UITrade::result; the window itself follows SocialState.
    uint64_t invite(const std::string& name);
    uint64_t answer(int32_t inviter_id, uint64_t invitation_id, bool accept);
    // Offers the whole stack in a bag slot.
    uint64_t offer_item(InventoryType::Id tab, int16_t slot, int32_t item_id);
    uint64_t offer_meso(int32_t amount);
    // Carries a fresh operation ID: the first confirmation locks both offers, the second settles.
    uint64_t confirm();
    uint64_t cancel();

    // Prompts a new invitation and opens UITrade over inventory, or hides it, from OwnerSocial.trade.
    void sync(const Inventory& inventory);

    // Player-facing text for a refused command (which_command is a TradeCommand tag).
    std::string refusal_text(pb_size_t which_command, kitty_game_v1_TradeCommandStatus status);
    std::string notice_text(kitty_game_v1_TradeNoticeKind kind);
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
