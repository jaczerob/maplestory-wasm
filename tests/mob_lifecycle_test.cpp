#include "support/assets.h"
#include "support/render_capture.h"

#include <doctest/doctest.h>

#include <tuple>
#include <vector>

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

namespace
{
    // Skill requests the mob AI attached to its reports, as (mob, skill, level).
    std::vector<std::tuple<int32_t, int32_t, int32_t>> skill_requests;
}

void jrc::game::TypedField::request_mob_skill(int32_t oid, int32_t skill_id, int32_t level)
{
    skill_requests.emplace_back(oid, skill_id, level);
}

TEST_CASE("a controlled Mano casts one listed skill on its WZ animation and reports it; an observed one never does")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skills("Skill.nx", nl::nx::skill);
    const jrc::Physics physics;
    for (int8_t control : {1, 0})
    {
        skill_requests.clear();
        jrc::Mob mano(9, 2220000, control, 4, 0, false, 0, {0, 0});
        for (int tick = 0; tick < 2000 && skill_requests.empty(); ++tick)
            mano.update(physics);
        if (!control)
        {
            CHECK(skill_requests.empty());
            continue;
        }
        REQUIRE(skill_requests.size() == 1);
        const auto [oid, skill, level] = skill_requests[0];
        CHECK(oid == 9);
        // Slow and the two defense buffs; the summon waits for 90% HP.
        CHECK(((skill == 126 && level == 7) || (skill == 112 && level == 1) || (skill == 113 && level == 1)));
    }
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

namespace
{
    size_t draws_of(const jrc::Mob& mob)
    {
        test_support::draws.clear();
        mob.draw(0, 0, 1.0f);
        return test_support::draws.size();
    }
}

TEST_CASE("mob skill buffs draw their MobSkill.img mob art; player-caused or artless statuses draw nothing")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skills("Skill.nx", nl::nx::skill);
    jrc::Mob snail(5, 100100, 0, 4, 0, false, 0, {0, 0});
    const size_t plain = draws_of(snail);
    REQUIRE(plain > 0);

    snail.set_buffs({{100, 150, true}, {142, 1, false}}); // Weapon attack up icon and Hard Skin body art.
    CHECK(draws_of(snail) == plain + 2);
    snail.set_buffs({{100, 150, true}, {100, 150, true}}); // One art per skill.
    CHECK(draws_of(snail) == plain + 1);
    snail.set_buffs({{2101003, -12, false}, {120, 1, false}}); // A player's slow; Seal has no mob art.
    CHECK(draws_of(snail) == plain);
    snail.set_buffs({});
    CHECK(draws_of(snail) == plain);
}

TEST_CASE("a weapon attack up raises the predicted touch attack by percent or addition")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile skills("Skill.nx", nl::nx::skill);
    const int32_t pad = nl::nx::mob["0100100.img"]["info"]["PADamage"];
    REQUIRE(pad > 0);
    jrc::Mob snail(5, 100100, 0, 4, 0, false, 0, {0, 0});
    const auto within = [&](int32_t top) {
        for (int i = 0; i < 50; ++i)
        {
            const auto attack = snail.create_touch_attack();
            REQUIRE(attack);
            CHECK(attack.watk <= top);
            CHECK(attack.watk >= static_cast<int32_t>(top * 0.8f));
        }
    };
    within(pad);
    snail.set_buffs({{100, 200, true}});
    within(pad * 2);
    snail.set_buffs({{150, 30, true}});
    within(pad + 30);
    snail.set_buffs({{150, -10'000, true}});
    within(0);
    snail.set_buffs({{140, 1, false}}); // Immunity does not change the attack.
    within(pad);
}

TEST_CASE("a mob skill summon plays its Summon.img effect; zero or unknown effects play nothing")
{
    test_support::NxFile mobs("Mob.nx", nl::nx::mob);
    test_support::NxFile strings("String.nx", nl::nx::string);
    test_support::NxFile effects("Effect.nx", nl::nx::effect);
    jrc::Mob plain(5, 100100, 0, 4, 0, false, 0, {0, 0});
    const size_t base = draws_of(plain);
    jrc::Mob none(6, 100100, 0, 4, 0, false, 0, {0, 0});
    none.show_summon(0);
    none.show_summon(9'999);
    CHECK(draws_of(none) == base);
    jrc::Mob summoned(7, 100100, 0, 4, 0, false, 0, {0, 0});
    summoned.show_summon(1);
    CHECK(draws_of(summoned) > base);
}
