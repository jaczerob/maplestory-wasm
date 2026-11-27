#pragma once
#include "Login.h"

#include "../Template/Singleton.h"

#include <cstdint>
#include <vector>

namespace jrc
{
    // World 0's channels from the server list and the channel whose character list is requested.
    // Channels are 0-based indices; the v83 world byte is always 0.
    class LoginChannels : public Singleton<LoginChannels>
    {
    public:
        // The saved channel when world 0 has it, otherwise the first.
        static uint8_t choose(uint8_t saved, size_t count);

        // One server-list entry: world 0 keeps its loads and requests the character list on the saved channel;
        // other worlds are ignored. False at the end of the list when no request is pending (no usable world 0).
        bool list(const World& world);
        // Requests the character list on channel; false when out of range or a request is in flight.
        bool request(uint8_t channel);
        // The requested character list arrived: its channel becomes the selected and saved one.
        void received();
        // The server refused the requested channel; false when no request was pending.
        bool rejected();
        // Forgets the channels and any request, as when returning to the login screen.
        void clear();

        const std::vector<int32_t>& get_loads() const { return loads; }
        uint8_t get_selected() const { return selected; }
        bool is_pending() const { return pending; }

    private:
        std::vector<int32_t> loads;
        uint8_t selected = 0;
        uint8_t requested = 0;
        bool pending = false;
    };
}
