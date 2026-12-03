#include "support/assets.h"

#include <doctest/doctest.h>

#include "client/Gameplay/MapleMap/Mob.h"
#include "client/Gameplay/Physics/Physics.h"
#include "client/Net/TypedField.h"
#include "nlnx/nx.hpp"

namespace jrc
{
    Text::Layout::Layout() {}
    Text::Text() : font(A12M), color(DARKGREY) {}
    Text::Text(Font f, Alignment a, Color c, Background b, const std::string& value, uint16_t width, bool format)
        : font(f), alignment(a), color(c), background(b), maxwidth(width), formatted(format), text(value) {}
    void Text::draw(const DrawArgument&) const {}
    void Text::change_color(Color value) { color = value; }
    void MobHpBar::draw(Point<int16_t>, int16_t) const {}
    Sound::Sound() : id(0) {}
    Sound::Sound(nl::node) : id(0) {}
    void Sound::play() const {}
    // Controlled mobs report their AI to the typed field; these cases ignore it.
    game::TypedField& game::TypedField::get()
    {
        static TypedField field;
        return field;
    }
    void game::TypedField::report_mob(int32_t, const PhysicsObject&, uint8_t, bool) {}
}

TEST_CASE("a server kill removes a snail without depending on a predicted hit")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    const jrc::Physics physics;
    for (int8_t control : {0, 1})
    {
        for (bool hit_first : {false, true})
        {
            jrc::Mob snail(1, 100100, control, 4, 0, false, 0, {0, 0});
            if (hit_first)
                snail.apply_damage(10, false);
            snail.kill(1);
            CHECK_FALSE(snail.is_alive());
            bool removed = false;
            for (int tick = 0; tick < 1000 && !removed; ++tick)
                removed = snail.update(physics) == -1;
            CHECK(removed);
            CHECK_FALSE(snail.is_active());
        }
    }
}

TEST_CASE("late movement and damage cannot interrupt a snail death")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    jrc::Mob snail(1, 100100, 0, 4, 0, false, 0, {0, 0});
    snail.kill(1);
    snail.apply_damage(10, false);
    snail.send_movement({0, 0}, {jrc::Movement(0, 0, 0, 0, 4, 1)});
    const jrc::Physics physics;
    bool removed = false;
    for (int tick = 0; tick < 1000 && !removed; ++tick)
        removed = snail.update(physics) == -1;
    CHECK(removed);
}

TEST_CASE("an in-flight projectile can land before the dying snail is removed")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    jrc::Mob snail(1, 100100, 0, 4, 0, false, 0, {0, 0});
    jrc::Attack attack;
    attack.damagetype = jrc::Attack::DMG_FIXED;
    attack.fixdamage = 10;
    attack.hitcount = 1;
    snail.calculate_damage(attack);
    snail.kill(1);
    const jrc::Physics physics;
    for (int tick = 0; tick < 100; ++tick)
        CHECK(snail.update(physics) != -1);
    CHECK(snail.is_active());
    snail.apply_damage(10, false);
    bool removed = false;
    for (int tick = 0; tick < 1000 && !removed; ++tick)
        removed = snail.update(physics) == -1;
    CHECK(removed);
}

TEST_CASE("rank one fixed damage stays ten and a predicted hit cannot kill a live snail")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    jrc::Mob snail(1, 100100, 1, 4, 0, false, 0, {0, 0});
    jrc::Attack attack;
    attack.damagetype = jrc::Attack::DMG_FIXED;
    attack.fixdamage = 10;
    attack.hitcount = 1;
    for (int cast = 0; cast < 100; ++cast)
    {
        const auto damage = snail.calculate_damage(attack);
        REQUIRE(damage.size() == 1);
        CHECK(damage[0].first == 10);
        CHECK_FALSE(damage[0].second);
        snail.apply_damage(damage[0].first, false);
        CHECK(snail.is_alive());
    }
}
