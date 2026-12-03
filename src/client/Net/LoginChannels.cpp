#include "LoginChannels.h"

#include "TypedLogin.h"

#include "../Configuration.h"

#include <utility>

namespace jrc
{
    uint8_t LoginChannels::choose(uint8_t saved, size_t count)
    {
        return saved < count ? saved : 0;
    }

    bool LoginChannels::list(std::vector<int32_t> channel_loads)
    {
        clear();
        loads = std::move(channel_loads);
        return request(choose(Setting<DefaultChannel>::get().load(), loads.size()));
    }

    bool LoginChannels::request(uint8_t channel)
    {
        if (pending || channel >= loads.size()) return false;

        pending = true;
        requested = channel;
        game::TypedLogin::get().select_channel(channel);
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
