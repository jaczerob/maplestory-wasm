#include "LoginChannels.h"

#include "Packets/LoginPackets.h"
#ifdef KITTY_TYPED_GAME
#include "TypedLogin.h"
#endif

#include "../Configuration.h"

#include <utility>

namespace jrc
{
    uint8_t LoginChannels::choose(uint8_t saved, size_t count)
    {
        return saved < count ? saved : 0;
    }

    bool LoginChannels::list(const ServerListEntry& entry)
    {
        if (entry.end) return pending;

        clear();
        loads = entry.chloads;
        request(choose(Setting<DefaultChannel>::get().load(), loads.size()));
        return true;
    }

    bool LoginChannels::request(uint8_t channel)
    {
        if (pending || channel >= loads.size()) return false;

        pending = true;
        requested = channel;
#ifdef KITTY_TYPED_GAME
        game::TypedLogin::get().select_channel(channel);
#else
        CharlistRequestPacket(channel).dispatch();
#endif
        return true;
    }

    void LoginChannels::received()
    {
        pending = false;
        selected = requested;
        Setting<DefaultChannel>::get().save(selected);
    }

    bool LoginChannels::rejected()
    {
        return std::exchange(pending, false);
    }

    void LoginChannels::clear()
    {
        loads.clear();
        selected = requested = 0;
        pending = false;
    }
}
