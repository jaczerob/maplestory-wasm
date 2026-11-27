#include "LoginChannels.h"

#include "Packets/LoginPackets.h"

#include "../Configuration.h"

#include <utility>

namespace jrc
{
    uint8_t LoginChannels::choose(uint8_t saved, size_t count)
    {
        return saved < count ? saved : 0;
    }

    bool LoginChannels::list(const World& world)
    {
        if (world.wid == -1) return pending;
        if (world.wid != 0) return true;

        clear();
        loads = world.chloads;
        request(choose(Setting<DefaultChannel>::get().load(), loads.size()));
        return true;
    }

    bool LoginChannels::request(uint8_t channel)
    {
        if (pending || channel >= loads.size()) return false;

        pending = true;
        requested = channel;
        CharlistRequestPacket(0, channel).dispatch();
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
