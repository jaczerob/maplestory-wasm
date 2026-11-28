#pragma once
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_channel_change.pb.h"
#endif

namespace jrc::channel
{
    // In-field channel changes exist on the typed wire only; the v83 build hides the Channel tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif

    // Requests the 0-based channel; false when nothing was sent. A Handoff moves the field, a refusal reaches UIChannel.
    bool change(uint8_t channel);

#ifdef KITTY_TYPED_GAME
    // Player-facing text for a ChannelChangeRejected reason.
    inline std::string refusal_text(kitty_game_v1_ChannelChangeRefusal reason)
    {
        switch (reason) {
        case kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_SAME_CHANNEL:
            return "You are already on that channel.";
        case kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_TRADE:
            return "You cannot change channels during a trade.";
        case kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_MINI_GAME:
            return "You cannot change channels during a mini game.";
        case kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_EVENT:
            return "You cannot change channels during an event.";
        case kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_BUSY:
            return "Finish your conversation before changing channels.";
        default:
            return "That channel is unavailable.";
        }
    }
#endif
}
