#include <doctest/doctest.h>
#include "client/Net/Packets/PlayerPackets.h"
#include "client/Character/Recovery.h"

TEST_CASE("HEAL_OVER_TIME uses the v83 wire layout")
{
    jrc::HealOverTimePacket packet(0x1234, -2, 3);
    const auto& bytes = packet.data();
    REQUIRE(bytes.size() == 15);
    CHECK(bytes[0] == 0x59);
    CHECK(bytes[1] == 0);
    CHECK(bytes[6] == 0);
    CHECK(bytes[7] == 0x14);
    CHECK(bytes[8] == 0);
    CHECK(bytes[9] == 0);
    CHECK(bytes[10] == 0x34);
    CHECK(bytes[11] == 0x12);
    CHECK(bytes[12] == -2);
    CHECK(bytes[13] == -1);
    CHECK(bytes[14] == 3);
}

TEST_CASE("HP and MP recover on one shared interval")
{
    jrc::RecoveryClock clock;
    int32_t hp = 50, mp = 50;
    auto update = [&](uint16_t elapsed) {
        if (clock.update(elapsed, true, hp < 100 || mp < 100, 10000))
        {
            hp += jrc::recovery_gain(10, 0, 1.0f, hp, 100, false);
            mp += jrc::recovery_gain(3, 0, 1.0f, mp, 100, false);
        }
    };
    update(9992);
    CHECK(hp == 50);
    CHECK(mp == 50);
    update(8);
    CHECK(hp == 60);
    CHECK(mp == 53);
    update(10000);
    CHECK(hp == 70);
    CHECK(mp == 56);

    clock.reset();
    hp = 100;
    update(9992); // MP is missing first; HP joins the same pending tick.
    hp = 90;
    update(8);
    CHECK(hp == 100);
    CHECK(mp == 59);
}

TEST_CASE("combat and full pools reset the shared recovery timer")
{
    jrc::RecoveryClock clock;
    CHECK_FALSE(clock.update(9992, true, true, 10000));
    CHECK_FALSE(clock.update(8, false, true, 10000));
    CHECK_FALSE(clock.update(9992, true, true, 10000));
    CHECK(clock.update(8, true, true, 10000));
    CHECK_FALSE(clock.update(9900, true, false, 10000));
    CHECK_FALSE(clock.update(9992, true, true, 10000));
    CHECK(clock.update(8, true, true, 10000));
}

TEST_CASE("shared recovery preserves passive intervals and rejects a zero interval")
{
    jrc::RecoveryClock clock;
    CHECK_FALSE(clock.update(4992, true, true, 5000));
    CHECK(clock.update(8, true, true, 5000));
    CHECK_FALSE(clock.update(30000, true, true, 31000));
    CHECK(clock.update(1000, true, true, 31000));
    CHECK_FALSE(clock.update(10000, true, true, 0));
    CHECK_FALSE(clock.update(9992, true, true, 10000));
    CHECK(clock.update(8, true, true, 10000));
}

TEST_CASE("recovery bonuses, sitting, and max caps apply")
{
    CHECK(jrc::recovery_gain(10, 30, 1.0f, 50, 100, false) == 40);
    CHECK(jrc::recovery_gain(10, 30, 1.0f, 50, 200, true) == 60);
    CHECK(jrc::recovery_gain(10, 3, 1.0f, 50, 100, false) == 13);
    CHECK(jrc::recovery_gain(10, 30, 1.1f, 50, 200, true) == 66);
    CHECK(jrc::recovery_gain(10, 1, 1.1f, 50, 200, true) == 18);
    CHECK(jrc::recovery_gain(10, 30, 2.0f, 95, 100, false) == 5);
    CHECK(jrc::recovery_gain(10, 30, 1.0f, 195, 200, false) == 5);
    CHECK(jrc::recovery_gain(10, 30, 1.0f, 100, 100, false) == 0);
}
