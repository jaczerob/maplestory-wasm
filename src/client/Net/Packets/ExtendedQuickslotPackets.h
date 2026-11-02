#pragma once

#include "../OutPacket.h"
#include "../../IO/Keyboard.h"

#include <stdexcept>

namespace jrc
{
    class LoadExtendedQuickslotsPacket : public OutPacket
    {
    public:
        LoadExtendedQuickslotsPacket() : OutPacket(EXTENDED_QUICKSLOTS)
        {
            write_byte(0);
        }
    };

    class SaveExtendedQuickslotsPacket : public OutPacket
    {
    public:
        explicit SaveExtendedQuickslotsPacket(const Keyboard::Quickslots& keys) : OutPacket(EXTENDED_QUICKSLOTS)
        {
            if (keys.size() < Keyboard::MIN_QUICKSLOTS || keys.size() > Keyboard::MAX_QUICKSLOTS)
                throw std::invalid_argument("Invalid extended quickslot count");
            write_byte(1);
            write_byte(static_cast<int8_t>(keys.size()));
            for (const uint8_t key : keys)
                write_byte(static_cast<int8_t>(key));
        }
    };
}
