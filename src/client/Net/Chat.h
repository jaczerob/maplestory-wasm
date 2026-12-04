#pragma once
#include <cstdint>
#include <string>

namespace jrc::chat
{
    // Sends a field chat line; the server echoes it to everyone in the field.
    void say(const std::string& text);
    // Whispers to a named character on this channel.
    void whisper(const std::string& target, const std::string& text);
    // Asks where a named character is; the result prints as a chat line.
    void find(const std::string& name);
    // Sends a party, buddy, guild, alliance or spouse chat line; the server echoes it to the sender.
    void party(const std::string& text);
    void buddy(const std::string& text);
    void guild(const std::string& text);
    void alliance(const std::string& text);
    void spouse(const std::string& text);
    // Shares the owner's face expression.
    void express(int32_t expression);
}
