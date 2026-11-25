#include "Runtime.h"

#include "../Constants.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <string_view>
#include <thread>
#include <utility>

namespace
{
    using jrc::bot::Options;
    using jrc::bot::Snapshot;
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::milliseconds;

    constexpr int timestep_ms = jrc::Constants::TIMESTEP;
    constexpr int max_duration_ms = 60000;
    constexpr int default_wait_ms = 10000;

    struct Reply
    {
        Snapshot state;
        const char* error = nullptr;
    };

    void print_reply(const Reply& reply)
    {
        const auto& state = reply.state;
        std::cout << std::boolalpha << "{\"ok\":" << (reply.error == nullptr)
            << ",\"phase\":" << std::quoted(state.phase)
            << ",\"connected\":" << state.connected << ",\"map_ready\":" << state.map_ready
            << ",\"map_id\":" << state.map_id << ",\"x\":" << state.x << ",\"y\":" << state.y
            << ",\"tick\":" << state.tick << ",\"login_error\":" << state.login_error;
        if (reply.error)
            std::cout << ",\"error\":" << std::quoted(reply.error);
        std::cout << '}' << std::endl;
    }

    bool parse_number(std::string_view text, int minimum, int maximum, int& number)
    {
        const auto* end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, number);
        return parsed.ec == std::errc{} && parsed.ptr == end && number >= minimum && number <= maximum;
    }

    int key_code(std::string_view name)
    {
        if (name.size() == 1)
        {
            const char ch = name.front();
            if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z'))
                return ch;
            if (ch >= 'a' && ch <= 'z')
                return GLFW_KEY_A + ch - 'a';
        }
        int number = 0;
        if (name.size() > 1 && name.front() == 'F' && parse_number(name.substr(1), 1, 12, number))
            return GLFW_KEY_F1 + number - 1;

        constexpr std::pair<std::string_view, int> named_keys[] = {
            {"ArrowLeft", GLFW_KEY_LEFT}, {"ArrowRight", GLFW_KEY_RIGHT},
            {"ArrowUp", GLFW_KEY_UP}, {"ArrowDown", GLFW_KEY_DOWN},
            {"Space", GLFW_KEY_SPACE}, {"Enter", GLFW_KEY_ENTER}, {"Escape", GLFW_KEY_ESCAPE},
            {"Tab", GLFW_KEY_TAB}, {"Shift", GLFW_KEY_LEFT_SHIFT},
            {"Control", GLFW_KEY_LEFT_CONTROL}, {"Alt", GLFW_KEY_LEFT_ALT}
        };
        for (const auto& [key, code] : named_keys)
            if (key == name)
                return code;
        return GLFW_KEY_UNKNOWN;
    }

    class Driver
    {
    public:
        Driver() : state(jrc::bot::snapshot()), ticker([this] { run(); }) {}

        ~Driver()
        {
            {
                std::lock_guard lock(mutex);
                stopping = true;
            }
            updated.notify_all();
            ticker.join();
        }

        Reply read(const char* error = nullptr)
        {
            std::lock_guard lock(mutex);
            return {state, error};
        }

        std::string inspect()
        {
            std::lock_guard lock(mutex);
            if (failure() || !state.map_ready)
                return {};
            return jrc::bot::inspect();
        }

        Reply act(std::string_view action, std::string_view argument)
        {
            std::lock_guard lock(mutex);
            if (const auto* error = failure())
                return {state, error};
            if (!state.map_ready)
                return {state, "map-not-ready"};
            return {state, jrc::bot::act(action, argument)};
        }

        Reply wait_for_map(std::optional<int32_t> map_id, int duration_ms)
        {
            std::unique_lock lock(mutex);
            const bool completed = updated.wait_for(lock, Milliseconds(duration_ms), [this, map_id] {
                return (state.map_ready && (!map_id || state.map_id == *map_id)) || failure();
            });
            if (!completed)
                return {state, "timeout"};
            return {state, failure()};
        }

        Reply hold(int code, int modifier, int duration_ms)
        {
            std::unique_lock lock(mutex);
            if (const auto* error = failure())
                return {state, error};
            if (!state.map_ready)
                return {state, "map-not-ready"};

            // A press spans at least one tick so movement sees the key before release.
            const auto end_tick = state.tick + (duration_ms + timestep_ms - 1) / timestep_ms;
            if (modifier != GLFW_KEY_UNKNOWN)
                route_key(modifier, true);
            route_key(code, true);
            const bool completed = updated.wait_for(lock, Milliseconds(duration_ms + 1000), [this, end_tick] {
                return state.tick >= end_tick || failure();
            });
            route_key(code, false);
            if (modifier != GLFW_KEY_UNKNOWN)
                route_key(modifier, false);
            if (!completed)
                return {state, "timeout"};
            return {state, failure()};
        }

    private:
        const char* failure() const
        {
            if (runtime_failed)
                return "runtime-failed";
            const std::string_view phase = state.phase;
            if (state.login_error || phase == "login-rejected")
                return "login-rejected";
            if (phase == "world-unavailable" || phase == "character-unavailable" ||
                phase == "pic-required" || phase == "closed")
                return state.phase;
            if (!state.connected)
                return "disconnected";
            return nullptr;
        }

        void route_key(int code, bool pressed)
        {
            try
            {
                jrc::bot::key(code, pressed);
            }
            catch (...)
            {
                mark_failed();
            }
        }

        void mark_failed()
        {
            runtime_failed = true;
            state.phase = "runtime-failed";
            state.map_ready = false;
        }

        void run()
        {
            std::unique_lock lock(mutex);
            constexpr Milliseconds step(timestep_ms);
            auto next_tick = Clock::now() + step;
            while (!updated.wait_until(lock, next_tick, [this] { return stopping || runtime_failed; }))
            {
                try
                {
                    jrc::bot::tick();
                    state = jrc::bot::snapshot();
                }
                catch (...)
                {
                    mark_failed();
                    std::cerr << "Game update failed.\n";
                }
                updated.notify_all();
                next_tick += step;
                if (next_tick <= Clock::now())
                    next_tick = Clock::now() + step;
            }
        }

        std::mutex mutex;
        std::condition_variable updated;
        Snapshot state;
        bool stopping = false;
        bool runtime_failed = false;
        std::thread ticker;
    };

    int run_commands()
    {
        Driver driver;
        for (std::string line; std::getline(std::cin, line);)
        {
            std::istringstream input(line);
            std::string command;
            if (!(input >> command))
                continue;

            std::string argument, value, duration_text, extra;
            input >> argument >> value >> duration_text >> extra;
            if (command == "quit" && argument.empty())
            {
                print_reply(driver.read());
                return 0;
            }
            if (command == "state" && argument.empty())
            {
                print_reply(driver.read());
                continue;
            }

            if (command == "inspect" && argument.empty())
            {
                const auto observed = driver.inspect();
                if (observed.empty())
                    print_reply(driver.read("map-not-ready"));
                else
                    std::cout << observed << std::endl;
                continue;
            }
            if (command == "act" && !argument.empty() && duration_text.empty())
            {
                print_reply(driver.act(argument, value));
                continue;
            }

            if (command == "wait" && extra.empty())
            {
                int duration_ms = default_wait_ms;
                if (argument == "map-ready" && duration_text.empty() &&
                    (value.empty() || parse_number(value, 1, max_duration_ms, duration_ms)))
                {
                    print_reply(driver.wait_for_map(std::nullopt, duration_ms));
                    continue;
                }
                int map_id = 0;
                if (argument == "map" && parse_number(value, 0, std::numeric_limits<int32_t>::max(), map_id) &&
                    (duration_text.empty() || parse_number(duration_text, 1, max_duration_ms, duration_ms)))
                {
                    print_reply(driver.wait_for_map(map_id, duration_ms));
                    continue;
                }
            }
            int duration_ms = timestep_ms;
            if (duration_text.empty() && ((command == "press" && value.empty()) ||
                (command == "hold" && parse_number(value, 1, max_duration_ms, duration_ms))))
            {
                const auto plus = argument.find('+');
                const int code = key_code(argument.substr(0, plus));
                const int modifier = plus == std::string::npos ? GLFW_KEY_UNKNOWN : key_code(argument.substr(plus + 1));
                if (code != GLFW_KEY_UNKNOWN && (plus == std::string::npos || (modifier != GLFW_KEY_UNKNOWN && modifier != code)))
                {
                    print_reply(driver.hold(code, modifier, duration_ms));
                    continue;
                }
            }
            print_reply(driver.read("invalid-command"));
        }
        return std::cin.bad() ? 1 : 0;
    }

    bool parse_options(int argc, char* argv[], Options& options)
    {
        for (int i = 1; i < argc; i += 2)
        {
            if (i + 1 == argc || !argv[i + 1][0])
                return false;
            const std::string_view flag = argv[i];
            const char* value = argv[i + 1];
            int number = 0;
            if (flag == "--assets")
                options.asset_root = value;
            else if (flag == "--character")
                options.character = value;
            else if (flag == "--host")
                options.host = value;
            else if (flag == "--port" && parse_number(value, 1, 65535, number))
                options.port = value;
            else if (flag == "--world" && parse_number(value, 0, 127, number))
                options.world = static_cast<uint8_t>(number);
            else if (flag == "--channel" && parse_number(value, 1, 255, number))
                options.channel = static_cast<uint8_t>(number);
            else
                return false;
        }
        return !options.asset_root.empty() && !options.character.empty();
    }

    constexpr auto usage =
        "kitty-bot --assets PATH --character NAME [--host HOST] [--port PORT] [--world ID] [--channel ID]\n"
        "kitty-bot --check-assets PATH\n"
        "Set KITTY_BOT_ACCOUNT and KITTY_BOT_PASSWORD before connecting.\n"
        "Commands\n"
        "  state, inspect, act ACTION [VALUE], press KEY, hold KEY[+KEY] MS, wait map-ready [MS], wait map ID [MS], quit\n";
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--help")
        {
            std::cout << usage;
            return 0;
        }
        if (argc == 3 && std::string_view(argv[1]) == "--check-assets")
        {
            const auto error = jrc::bot::load_assets(argv[2]);
            if (!error.empty())
            {
                std::cerr << error << '\n';
                return 1;
            }
            std::cout << "{\"ok\":true}\n";
            return 0;
        }

        Options options;
        if (!parse_options(argc, argv, options))
        {
            std::cerr << usage;
            return 2;
        }
        const auto* account = std::getenv("KITTY_BOT_ACCOUNT");
        const auto* password = std::getenv("KITTY_BOT_PASSWORD");
        if (!account || !*account || !password || !*password)
        {
            std::cerr << "Set KITTY_BOT_ACCOUNT and KITTY_BOT_PASSWORD before connecting.\n";
            return 2;
        }
        if (const auto error = jrc::bot::start(options, account, password); !error.empty())
        {
            std::cerr << error << '\n';
            return 1;
        }
        return run_commands();
    }
    catch (...)
    {
        std::cerr << "Bot failed.\n";
        return 1;
    }
}
