#include <doctest/doctest.h>

#include "client/Net/Handlers/Helpers/QuickslotParser.h"
#include "client/Net/Handlers/Helpers/ExtendedQuickslotParser.h"
#include "client/Net/Packets/ExtendedQuickslotPackets.h"
#include "client/Net/Packets/PlayerPackets.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace
{
    void append_int32(std::vector<int8_t>& bytes, int32_t value)
    {
        const uint32_t raw = static_cast<uint32_t>(value);
        for (int shift = 0; shift < 32; shift += 8)
        {
            bytes.push_back(static_cast<int8_t>(raw >> shift));
        }
    }
}

TEST_CASE("Quickslot change packet sends eight int32 key codes")
{
    const jrc::Keyboard::Quickslots keys{ 42, 82, 71, 73, 29, 83, 79, 255, 67, 68, 69, 70 };
    const jrc::ChangeQuickslotPacket packet(keys);
    const auto& bytes = packet.data();

    REQUIRE(bytes.size() == 2 + jrc::Keyboard::MIN_QUICKSLOTS * 4);
    CHECK(static_cast<uint8_t>(bytes[0]) == 0xB7);
    CHECK(static_cast<uint8_t>(bytes[1]) == 0);
    for (size_t i = 0; i < jrc::Keyboard::MIN_QUICKSLOTS; ++i)
    {
        CHECK(static_cast<uint8_t>(bytes[2 + i * 4]) == keys[i]);
        CHECK(static_cast<uint8_t>(bytes[3 + i * 4]) == 0);
        CHECK(static_cast<uint8_t>(bytes[4 + i * 4]) == 0);
        CHECK(static_cast<uint8_t>(bytes[5 + i * 4]) == 0);
    }
}

TEST_CASE("Quickslot init restores native defaults or decodes all custom keys")
{
    std::array<int8_t, 1> defaults{ 0 };
    jrc::InPacket default_packet(defaults.data(), defaults.size());
    jrc::Keyboard::Quickslots keys{};
    jrc::parse_quickslot_init(default_packet, keys);
    CHECK(keys == jrc::Keyboard::DEFAULT_QUICKSLOTS);

    std::vector<int8_t> custom{ 1 };
    const std::array<int32_t, 8> wire_keys{ 42, -128, -1, 0, 82, 71, 73, 255 };
    for (int32_t key : wire_keys)
    {
        append_int32(custom, key);
    }
    jrc::InPacket custom_packet(custom.data(), custom.size());
    jrc::parse_quickslot_init(custom_packet, keys);
    CHECK(keys == (jrc::Keyboard::Quickslots{ 42, 128, 255, 0, 82, 71, 73, 255, 67, 68, 69, 70 }));
}

TEST_CASE("Malformed quickslot init leaves the existing layout unchanged")
{
    const jrc::Keyboard::Quickslots existing{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    const std::array<int8_t, 2> trailing{ 0, 0 };
    jrc::Keyboard::Quickslots keys = existing;
    jrc::InPacket trailing_packet(trailing.data(), trailing.size());
    CHECK_THROWS_AS(jrc::parse_quickslot_init(trailing_packet, keys), jrc::PacketError);
    CHECK(keys == existing);

    std::vector<int8_t> invalid{ 1 };
    for (size_t i = 0; i < 8; ++i)
    {
        append_int32(invalid, i == 7 ? 256 : static_cast<int32_t>(i));
    }
    jrc::InPacket invalid_packet(invalid.data(), invalid.size());
    CHECK_THROWS_AS(jrc::parse_quickslot_init(invalid_packet, keys), jrc::PacketError);
    CHECK(keys == existing);

    invalid[1] = static_cast<int8_t>(0x7F);
    invalid[2] = static_cast<int8_t>(0xFF);
    invalid[3] = static_cast<int8_t>(0xFF);
    invalid[4] = static_cast<int8_t>(0xFF); // -129 is outside the signed-byte range.
    jrc::InPacket signed_overflow_packet(invalid.data(), invalid.size());
    CHECK_THROWS_AS(jrc::parse_quickslot_init(signed_overflow_packet, keys), jrc::PacketError);
    CHECK(keys == existing);

    const std::array<int8_t, 5> truncated{ 1, 0, 0, 0, 0 };
    jrc::InPacket truncated_packet(truncated.data(), truncated.size());
    CHECK_THROWS_AS(jrc::parse_quickslot_init(truncated_packet, keys), jrc::PacketError);
    CHECK(keys == existing);
}

TEST_CASE("Legacy eight-slot init preserves expanded account slots")
{
    jrc::Keyboard::Quickslots keys(24, 99);
    const std::vector<int8_t> custom{1, 42, 0, 0, 0, 82, 0, 0, 0, 71, 0, 0, 0,
        73, 0, 0, 0, 29, 0, 0, 0, 83, 0, 0, 0, 79, 0, 0, 0, 81, 0, 0, 0};
    jrc::InPacket packet(custom.data(), custom.size());
    jrc::parse_quickslot_init(packet, keys);
    CHECK(std::vector<uint8_t>(keys.begin(), keys.begin() + 8) ==
        (std::vector<uint8_t>{42, 82, 71, 73, 29, 83, 79, 81}));
    CHECK(std::all_of(keys.begin() + 8, keys.end(), [](uint8_t key) { return key == 99; }));
}

TEST_CASE("Extended quickslot requests save every key and load without extra fields")
{
    const jrc::LoadExtendedQuickslotsPacket load;
    REQUIRE(load.data().size() == 3);
    CHECK(static_cast<uint8_t>(load.data()[0]) == 0xE1);
    CHECK(static_cast<uint8_t>(load.data()[1]) == 1);
    CHECK(static_cast<uint8_t>(load.data()[2]) == 0);

    for (const size_t count : {8u, 12u, 24u})
    {
        const jrc::Keyboard::Quickslots keys(count, 255);
        const jrc::SaveExtendedQuickslotsPacket save(keys);
        REQUIRE(save.data().size() == count + 4);
        CHECK(static_cast<uint8_t>(save.data()[0]) == 0xE1);
        CHECK(static_cast<uint8_t>(save.data()[1]) == 1);
        CHECK(static_cast<uint8_t>(save.data()[2]) == 1);
        CHECK(static_cast<uint8_t>(save.data()[3]) == count);
        CHECK(static_cast<uint8_t>(save.data().back()) == 255);
    }
    const jrc::Keyboard::Quickslots invalid_keys(25, 1);
    CHECK_THROWS_AS(jrc::SaveExtendedQuickslotsPacket{invalid_keys}, std::invalid_argument);
}

TEST_CASE("Extended quickslot parser accepts 8 through 24 keys and rejects malformed responses")
{
    for (const uint8_t count : {8, 12, 24})
    {
        std::vector<int8_t> bytes{ 0, static_cast<int8_t>(count) };
        for (uint8_t key = 0; key < count; ++key)
            bytes.push_back(static_cast<int8_t>(key));
        jrc::InPacket packet(bytes.data(), bytes.size());
        const auto response = jrc::parse_extended_quickslots(packet);
        CHECK(response.status == 0);
        CHECK(response.keys.size() == count);
        CHECK(response.keys.back() == static_cast<uint8_t>(count - 1));
    }

    const std::vector<int8_t> error{ 2 };
    jrc::InPacket error_packet(error.data(), error.size());
    CHECK(jrc::parse_extended_quickslots(error_packet).status == 2);

    const std::vector<int8_t> invalid_count{ 0, 25 };
    jrc::InPacket invalid_packet(invalid_count.data(), invalid_count.size());
    CHECK_THROWS_AS(jrc::parse_extended_quickslots(invalid_packet), jrc::PacketError);

    const std::vector<int8_t> short_count{ 0, 7 };
    jrc::InPacket short_packet(short_count.data(), short_count.size());
    CHECK_THROWS_AS(jrc::parse_extended_quickslots(short_packet), jrc::PacketError);

    const std::vector<int8_t> trailing{ 2, 0 };
    jrc::InPacket trailing_packet(trailing.data(), trailing.size());
    CHECK_THROWS_AS(jrc::parse_extended_quickslots(trailing_packet), jrc::PacketError);
}
