#pragma once
#include <cstdint>
#include <string>

namespace jrc::chat
{
    // Sends a field chat line; the server echoes it to everyone in the field.
    void say(const std::string& text);
    // Whispers to a named character on this channel.
    void whisper(const std::string& target, const std::string& text);
    // Sends a party chat line; only the typed server echoes it to the sender.
    void party(const std::string& text);
#ifdef KITTY_TYPED_GAME
    constexpr bool party_echoed = true;
#else
    constexpr bool party_echoed = false;
#endif
    // Shares the owner's face expression; the v83 build only shows it locally.
    void express(int32_t expression);
}
