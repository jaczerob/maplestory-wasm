#include "Channel.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIChannel.h"
#include "../IO/UITypes/UIStatusBar.h"
#endif

namespace jrc::channel
{
#ifdef KITTY_TYPED_GAME
    bool change(uint8_t channel) { return game::TypedField::get().change_channel(channel + 1); }
#else
    bool change(uint8_t) { return false; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    bool TypedField::change_channel(int32_t channel_id)
    {
        if (!active_ || channel_change_ || channel_id < 1 || channel_id > 255) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_change_channel_tag;
        cmd.body.change_channel.channel_id = channel_id;
        channel_change_ = send(cmd);
        return channel_change_ != 0;
    }

    // Shows the reason in the selector and as a status line; the field stays active.
    void TypedField::channel_rejected(kitty_game_v1_ChannelChangeRefusal reason)
    {
        channel_change_ = 0;
        const auto text = channel::refusal_text(reason);
        if (auto selector = UI::get().get_element<UIChannel>()) selector->rejected(text);
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::RED);
    }
}
#endif
