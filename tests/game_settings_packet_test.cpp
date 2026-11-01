#include "client/Net/Handlers/Helpers/GameSettingsParser.h"
#include "client/Net/Packets/GameSettingsPackets.h"
#include <doctest/doctest.h>

using namespace jrc;

TEST_CASE("Account settings preserve zero percentages, mute, and minimap mode on the wire")
{
    GameSettings value{{0, 100, 30, 0}, true, false, true};
    const auto bytes = GameSettingsPacket(value).data();
    InPacket packet(bytes.data(), bytes.size());
    CHECK(packet.read_short() == 480);
    CHECK(packet.read_byte() == 1);
    const auto decoded = parse_game_settings(packet);
    CHECK(decoded.percent == value.percent);
    CHECK(decoded.bgm_muted);
    CHECK_FALSE(decoded.sfx_muted);
    CHECK(decoded.minimap_simple);
    const auto load = GameSettingsPacket().data();
    CHECK(load == std::vector<int8_t>{-32, 1, 0});
}

TEST_CASE("Malformed account settings cannot be applied")
{
    const std::vector<int8_t> valid{50, 50, 0, 0, 50, 50, 0};
    for (size_t i = 0; i < valid.size(); ++i)
    {
        auto bytes = valid;
        bytes[i] = i == 2 || i == 3 || i == 6 ? 2 : 101;
        InPacket packet(bytes.data(), bytes.size());
        CHECK_THROWS_AS(parse_game_settings(packet), PacketError);
    }
    for (const size_t length : {size_t(0), size_t(6), size_t(8)})
    {
        std::vector<int8_t> bytes(length);
        InPacket packet(bytes.data(), bytes.size());
        CHECK_THROWS_AS(parse_game_settings(packet), PacketError);
    }
}
