#pragma once
#include "session.pb.h"
#include <string>

namespace jrc::game {
// The notice for a refused sign-in or selection request; a retryable rate limit asks to try again.
inline std::string login_error_text(const kitty_game_v1_ProtocolError& error)
{
    if (error.code == kitty_game_v1_ErrorCode_ERROR_CODE_RATE_LIMITED && error.retryable)
        return "Too many attempts. Try again shortly.";
    if (error.safe_message && *error.safe_message) return error.safe_message;
    return "The game service rejected the request.";
}
}
