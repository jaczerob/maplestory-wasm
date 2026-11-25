#pragma once

#include "../Net/PacketHandler.h"

namespace jrc::bot
{
    class TradeHandler : public PacketHandler
    {
    public:
        void handle(InPacket& packet) const override;
    };
}
