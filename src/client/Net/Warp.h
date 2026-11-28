#pragma once
#include <string>

namespace jrc::warp
{
    // Requests a cross-map or scripted portal; false when no request was sent.
    bool enter(const std::string& name);
    // Requests an in-map portal; false means the caller moves the player itself (legacy wire).
    bool enter_in_map(const std::string& name);
}
