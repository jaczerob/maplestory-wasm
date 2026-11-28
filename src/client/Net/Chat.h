#pragma once
#include <cstdint>
#include <string>

namespace jrc::chat
{
    // Sends a field chat line; the server echoes it to everyone in the field.
    void say(const std::string& text);
    // Whispers to a named character on this channel.
    void whisper(const std::string& target, const std::string& text);
    // Shares the owner's face expression; the v83 build only shows it locally.
    void express(int32_t expression);
}
