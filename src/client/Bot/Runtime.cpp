#include "Runtime.h"

#include "Login.h"

#include "../Configuration.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../Net/Login.h"
#include "../Net/Packets/LoginPackets.h"
#include "../Net/Packets/SelectCharPackets.h"
#include "../Net/Session.h"
#include "../Runtime/ClientRuntime.h"
#include "../Timer.h"

#include <algorithm>

namespace jrc::bot
{
    namespace
    {
        enum class Phase
        {
            STARTING, AUTHENTICATING, WORLD_LIST, CHARACTER_LIST, LOADING_MAP, IN_GAME,
            LOGIN_REJECTED, WORLD_UNAVAILABLE, CHARACTER_UNAVAILABLE, PIC_REQUIRED,
            DISCONNECTED, CLOSED
        };

        Phase phase = Phase::STARTING;
        uint64_t ticks = 0;
        int32_t login_error = 0;
        uint8_t world_id = 0;
        uint8_t channel = 1;
        bool channel_available = false;
        std::string character_name;

        const char* phase_name(Phase value)
        {
            switch (value)
            {
            case Phase::STARTING: return "starting";
            case Phase::AUTHENTICATING: return "authenticating";
            case Phase::WORLD_LIST: return "world-list";
            case Phase::CHARACTER_LIST: return "character-list";
            case Phase::LOADING_MAP: return "loading-map";
            case Phase::IN_GAME: return "in-game";
            case Phase::LOGIN_REJECTED: return "login-rejected";
            case Phase::WORLD_UNAVAILABLE: return "world-unavailable";
            case Phase::CHARACTER_UNAVAILABLE: return "character-unavailable";
            case Phase::PIC_REQUIRED: return "pic-required";
            case Phase::DISCONNECTED: return "disconnected";
            case Phase::CLOSED: return "closed";
            }
            return "unknown";
        }
    }

    std::string start(const Options& options, const std::string& account, const std::string& password)
    {
        if (phase != Phase::STARTING)
            return "The client has already started.";
        if (account.empty() || password.empty() || options.character.empty() || options.channel == 0)
            return "An account, password, character and positive channel are required.";

        if (auto error = load_assets(options.asset_root); !error.empty())
            return error;
        if (Error error = init_game())
            return std::string(error.get_message()) + error.get_args();

        Setting<MapleStoryServerIp>::get().save(options.host);
        Setting<MapleStoryServerPort>::get().save(options.port);
        if (Session::get().init())
            return "Could not connect to the local login server.";

        world_id = options.world;
        channel = options.channel;
        character_name = options.character;
        Timer::get().start();
        phase = Phase::AUTHENTICATING;
        LoginPacket(account, password).dispatch();
        return {};
    }

    void tick()
    {
        if (phase == Phase::STARTING || phase == Phase::CLOSED || phase == Phase::DISCONNECTED)
            return;
        if (!UI::get().not_quitted())
        {
            phase = Phase::CLOSED;
            return;
        }
        if (!Session::get().is_connected())
        {
            phase = Phase::DISCONNECTED;
            return;
        }

        update_game();
        ++ticks;
        if (!Session::get().is_connected())
        {
            phase = Phase::DISCONNECTED;
            return;
        }

        if (phase == Phase::LOADING_MAP || phase == Phase::IN_GAME)
            phase = Stage::get().is_map_ready() ? Phase::IN_GAME : Phase::LOADING_MAP;
    }

    Snapshot snapshot()
    {
        Snapshot result;
        result.phase = phase_name(phase);
        result.connected = Session::get().is_connected();
        result.tick = ticks;
        result.login_error = login_error;
        auto& stage = Stage::get();
        result.map_ready = result.connected && phase == Phase::IN_GAME && stage.is_map_ready();

        if (result.map_ready)
        {
            auto position = stage.get_player().get_position();
            result.map_id = stage.get_mapid();
            result.x = position.x();
            result.y = position.y();
        }
        return result;
    }

    void key(int code, bool pressed)
    {
        // Releases can arrive while a field transition is in progress.
        if (phase == Phase::IN_GAME || (!pressed && phase == Phase::LOADING_MAP))
            UI::get().send_key(code, pressed);
    }

    bool login_result(int32_t reason)
    {
        if (reason)
        {
            login_error = reason;
            phase = Phase::LOGIN_REJECTED;
            return false;
        }
        if (phase != Phase::AUTHENTICATING)
            return false;

        phase = Phase::WORLD_LIST;
        return true;
    }

    void server_list(const std::vector<World>& worlds, bool complete)
    {
        if (phase != Phase::WORLD_LIST)
            return;

        channel_available = channel_available || std::any_of(worlds.begin(), worlds.end(), [](const World& world) {
            return static_cast<uint8_t>(world.wid) == world_id && channel <= world.channelcount;
        });
        if (!complete)
            return;
        if (!channel_available)
        {
            phase = Phase::WORLD_UNAVAILABLE;
            return;
        }

        phase = Phase::CHARACTER_LIST;
        CharlistRequestPacket(world_id, channel - 1).dispatch();
    }

    void character_list(const std::vector<CharEntry>& characters, int8_t pic)
    {
        if (phase != Phase::CHARACTER_LIST)
            return;

        auto character = std::find_if(characters.begin(), characters.end(), [](const CharEntry& entry) {
            return entry.stats.name == character_name;
        });
        if (character == characters.end())
        {
            phase = Phase::CHARACTER_UNAVAILABLE;
            return;
        }

        constexpr int8_t pic_disabled = 2;
        if (pic != pic_disabled)
        {
            phase = Phase::PIC_REQUIRED;
            return;
        }

        phase = Phase::LOADING_MAP;
        SelectCharPacket(character->cid).dispatch();
    }
}
