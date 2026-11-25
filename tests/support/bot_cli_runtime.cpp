#include "../../src/client/Bot/Runtime.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

namespace jrc::bot
{
    std::string inspect() { return "{\"ok\":true,\"fixture\":true}"; }
    const char* act(std::string_view command, std::string_view argument)
    {
        return command == "fixture" && argument == "valid" ? nullptr : "invalid-action";
    }
    namespace
    {
        Snapshot state;
        bool stalled = false;
        bool right_held = false;
        uint64_t portal_tick = 0;
    }

    std::string load_assets(const std::filesystem::path& root)
    {
        return root == "fixture-assets" ? "" : "Asset directory unavailable.";
    }

    std::string start(const Options& options, const std::string&, const std::string&)
    {
        if (options.host == "offline")
            return "Server unavailable.";
        stalled = options.host == "stalled";
        state.connected = true;
        state.phase = "authenticating";
        return {};
    }

    void tick()
    {
        ++state.tick;
        if (!stalled && state.tick == 4)
        {
            state.map_ready = true;
            state.map_id = 100000000;
            state.phase = "in-game";
        }
        if (right_held)
            ++state.x;
        if (portal_tick && state.tick == portal_tick)
            state.map_id = 200000000;
    }

    Snapshot snapshot()
    {
        return state;
    }

    void key(int code, bool pressed)
    {
        if (code == GLFW_KEY_RIGHT)
            right_held = pressed;
        if (code == GLFW_KEY_UP && pressed)
            portal_tick = state.tick + 6;
    }
}
