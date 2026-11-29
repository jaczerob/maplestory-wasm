#pragma once
#include <cstdint>
#include <string>

namespace jrc::chat
{
    // Sends a field chat line; the server echoes it to everyone in the field.
    void say(const std::string& text);
    // Whispers to a named character on this channel.
    void whisper(const std::string& target, const std::string& text);
    // Sends a party, buddy, guild or alliance chat line; only the typed server echoes it to the sender.
    void party(const std::string& text);
    void buddy(const std::string& text);
    void guild(const std::string& text);
    void alliance(const std::string& text);
#ifdef KITTY_TYPED_GAME
    // Spouse chat is typed only; the v83 build has no Spouse target.
    void spouse(const std::string& text);
    constexpr bool group_echoed = true;
#else
    constexpr bool group_echoed = false;
#endif
    // Shares the owner's face expression; the v83 build only shows it locally.
    void express(int32_t expression);
}
