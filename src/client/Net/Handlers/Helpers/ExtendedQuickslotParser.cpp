#include "ExtendedQuickslotParser.h"

#include <utility>

namespace jrc
{
    ExtendedQuickslotResponse parse_extended_quickslots(InPacket& recv)
    {
        const uint8_t status = static_cast<uint8_t>(recv.read_byte());
        if (status == 2)
        {
            if (recv.length() != 0)
                throw PacketError("Unexpected extended quickslot error payload");
            return { status, {} };
        }
        if (status > 1)
            throw PacketError("Invalid extended quickslot status");

        const uint8_t count = static_cast<uint8_t>(recv.read_byte());
        if (count < Keyboard::MIN_QUICKSLOTS || count > Keyboard::MAX_QUICKSLOTS || recv.length() != count)
            throw PacketError("Invalid extended quickslot layout payload");

        Keyboard::Quickslots keys;
        keys.reserve(count);
        for (uint8_t i = 0; i < count; ++i)
            keys.push_back(static_cast<uint8_t>(recv.read_byte()));
        return { status, std::move(keys) };
    }
}
