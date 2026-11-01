#include "client/Net/Handlers/Helpers/GameSettingsParser.h"
#include "client/Net/Packets/GameSettingsPackets.h"
#include <doctest/doctest.h>

using namespace jrc;

TEST_CASE("Account settings preserve the seven-byte wire shape and clear the legacy minimap flag")
{
    GameSettings value{{0, 100, 30, 0}, true, false};
    const auto bytes = GameSettingsPacket(value).data();
    CHECK(bytes.size() == 10);
    CHECK(bytes[9] == 0);
    InPacket packet(bytes.data(), bytes.size());
    CHECK(packet.read_short() == 480);
    CHECK(packet.read_byte() == 1);
    const auto decoded = parse_game_settings(packet);
    CHECK(decoded.percent == value.percent);
    CHECK(decoded.bgm_muted);
    CHECK_FALSE(decoded.sfx_muted);
    const auto load = GameSettingsPacket().data();
    CHECK(load == std::vector<int8_t>{-32, 1, 0});
}

TEST_CASE("Legacy minimap setting byte is accepted and ignored")
{
    const std::vector<int8_t> bytes{30, 40, 0, 1, 20, 10, 1};
    InPacket packet(bytes.data(), bytes.size());
    const auto decoded = parse_game_settings(packet);
    CHECK((decoded.percent == std::array<uint8_t, 4>{30, 40, 20, 10}));
    CHECK_FALSE(decoded.bgm_muted);
    CHECK(decoded.sfx_muted);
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
