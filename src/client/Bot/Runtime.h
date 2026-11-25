#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace jrc::bot
{
    struct Options
    {
        std::filesystem::path asset_root;
        std::string host = "127.0.0.1";
        std::string port = "8484";
        std::string character;
        uint8_t world = 0;
        uint8_t channel = 1;
    };

    struct Snapshot
    {
        const char* phase = "starting";
        bool connected = false;
        bool map_ready = false;
        int32_t map_id = 0;
        int16_t x = 0;
        int16_t y = 0;
        uint64_t tick = 0;
        int32_t login_error = 0;
    };

    // Startup methods return an error message on failure.
    std::string load_assets(const std::filesystem::path& root);
    std::string start(const Options& options, const std::string& account, const std::string& password);
    void tick();
    Snapshot snapshot();
    void key(int code, bool pressed);
    std::string inspect();
    const char* act(std::string_view command, std::string_view argument);
}
