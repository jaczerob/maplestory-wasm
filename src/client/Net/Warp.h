#pragma once
#include <cstdint>
#include <string>

namespace jrc::warp
{
    // Requests a portal; false when no request was sent. In-map portals answer with a movement reset.
    bool enter(const std::string& name);
    // Requests the warp at the end of an intro scene; the server knows the scene's map itself.
    void complete_intro_scene();
}
