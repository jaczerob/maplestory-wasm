#pragma once
#include <cstdint>
#include <string>

namespace jrc::warp
{
    // Requests a cross-map or scripted portal; false when no request was sent.
    bool enter(const std::string& name);
    // Requests an in-map portal; false means the caller moves the player itself (legacy wire).
    bool enter_in_map(const std::string& name);
    // Requests the warp at the end of an intro scene; the typed server knows the scene's map itself.
    void complete_intro_scene(int32_t mapid);
}
