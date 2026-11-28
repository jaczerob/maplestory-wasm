#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>

namespace jrc::messenger
{
    // The messenger exists on the typed wire only; the v83 build hides the Messenger tile.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
    // Seats in one room, as the world registry allows.
    inline constexpr size_t SEATS = 3;
    // Chat lines kept for the current room, as the client-v1 messenger kept.
    inline constexpr size_t LOG_LIMIT = 64;
    // Longest room line the server's messenger chat rule accepts.
    inline constexpr size_t TEXT_LIMIT = 256;

    // Messenger commands: the request sequence, zero when nothing was sent. MessengerCommandResult prints a
    // status line and reaches UIMessenger::result; the room itself changes through SocialState.
    uint64_t create();
    uint64_t invite(const std::string& name);
    uint64_t join(int32_t room_id);
    uint64_t decline(int32_t room_id);
    uint64_t leave();
    // Sends a room chat line; the server echoes it to every member, the sender included.
    void say(const std::string& text);

    // The current room's chat lines as "Name: text", oldest first, and a count that grows with each line.
    const std::deque<std::string>& lines();
    uint64_t received();
#else
    inline constexpr bool SUPPORTED = false;
#endif
}
