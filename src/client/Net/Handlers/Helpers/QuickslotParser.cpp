#include "QuickslotParser.h"

#include <algorithm>

namespace jrc
{
    void parse_quickslot_init(InPacket& recv, Keyboard::Quickslots& keys)
    {
        const int8_t custom = recv.read_byte();
        if (custom == 0)
        {
            if (recv.length() != 0)
            {
                throw PacketError("Unexpected quickslot default payload");
            }
            if (keys.size() < Keyboard::DEFAULT_QUICKSLOTS.size())
                for (size_t i = keys.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
                    keys.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);
            std::copy_n(Keyboard::DEFAULT_QUICKSLOTS.begin(), Keyboard::MIN_QUICKSLOTS, keys.begin());
            return;
        }
        if (custom != 1 || recv.length() != Keyboard::MIN_QUICKSLOTS * sizeof(int32_t))
        {
            throw PacketError("Invalid quickslot layout payload");
        }

        Keyboard::Quickslots parsed = keys;
        if (parsed.size() < Keyboard::DEFAULT_QUICKSLOTS.size())
            for (size_t i = parsed.size(); i < Keyboard::DEFAULT_QUICKSLOTS.size(); ++i)
                parsed.push_back(Keyboard::DEFAULT_QUICKSLOTS[i]);
        for (size_t i = 0; i < Keyboard::MIN_QUICKSLOTS; ++i)
        {
            const int32_t value = recv.read_int();
            if (value < -128 || value > 255)
            {
                throw PacketError("Quickslot key is outside byte range");
            }
            parsed[i] = static_cast<uint8_t>(value);
        }
        keys = parsed;
    }
}
