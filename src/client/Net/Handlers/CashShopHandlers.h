#pragma once
#include "../PacketHandler.h"

#include <cstdint>
#include <string>

namespace jrc
{
    // The v83 Cash Shop failure text for an operation error code.
    std::string cash_shop_error(uint8_t code);

    class SetCashShopHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };
    class CashBalanceHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };
    class CashOperationHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };
    class ChangeChannelHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };
}
