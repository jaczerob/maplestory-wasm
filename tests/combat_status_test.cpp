#include <doctest/doctest.h>

#include <cstdint>
#include <vector>

#include "client/Net/CombatStatus.h"

using namespace jrc;

namespace
{
    kitty_game_v1_PlayerAilment ailment(kitty_game_v1_AilmentKind kind, bool has_value = false, int32_t value = 0)
    {
        kitty_game_v1_PlayerAilment a{};
        a.kind = kind;
        a.has_value = has_value;
        a.value = value;
        return a;
    }

    OwnerAilments::State state_of(std::vector<kitty_game_v1_PlayerAilment> list, const int16_t* seducer = nullptr,
        int16_t owner_x = 0, bool facing_right = true)
    {
        kitty_game_v1_OwnerSkills skills{};
        skills.ailments = list.data();
        skills.ailments_count = static_cast<pb_size_t>(list.size());
        return combat_status::owner_ailments(skills, seducer, owner_x, facing_right);
    }

    OwnerAilments with(const OwnerAilments::State& state)
    {
        OwnerAilments ailments;
        ailments.set(state);
        return ailments;
    }
}

TEST_CASE("Owner ailments map each kind; Curse, Poison and unknown kinds change nothing here")
{
    const auto none = state_of({});
    CHECK_FALSE((none.stun || none.confuse || none.weaken || none.darkness || none.seal));
    CHECK(none.seduce == 0);
    CHECK(none.slow == 0);

    const auto all = state_of({ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_STUN),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_CONFUSE), ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_WEAKEN),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_DARKNESS), ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SEAL),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW, true, 80)});
    CHECK((all.stun && all.confuse && all.weaken && all.darkness && all.seal));
    CHECK(all.slow == 80);

    const auto inert = state_of({ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_CURSE),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_POISON, true, 50), ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_ZOMBIFY),
        ailment(static_cast<kitty_game_v1_AilmentKind>(99)), ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW)});
    CHECK_FALSE((inert.stun || inert.confuse || inert.weaken || inert.darkness || inert.seal));
    CHECK(inert.slow == 0); // Slow without a value cuts nothing.
}

TEST_CASE("Seduce walks toward its caster, or the way the owner faces when the caster is unknown")
{
    const auto seduce = ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SEDUCE);
    const int16_t left = -50, right = 50, same = 0;
    CHECK(state_of({seduce}, &left, 0).seduce == -1);
    CHECK(state_of({seduce}, &right, 0).seduce == 1);
    CHECK(state_of({seduce}, &same, 0).seduce == 1);
    CHECK(state_of({seduce}, nullptr, 0, true).seduce == 1);
    CHECK(state_of({seduce}, nullptr, 0, false).seduce == -1);
}

TEST_CASE("Ailments gate input: Stun and Seduce stop moves, Weaken jumps, Confuse swaps left and right")
{
    const auto free = with({});
    for (const auto key : {KeyAction::LEFT, KeyAction::RIGHT, KeyAction::UP, KeyAction::DOWN, KeyAction::JUMP})
    {
        CAPTURE(key);
        CHECK(free.allows(key));
        CHECK(free.remap(key) == key);
        CHECK_FALSE(with({true}).allows(key));
    }
    CHECK(free.forced_walk() == KeyAction::NOACTION);
    CHECK((free.can_attack() && free.can_use_skill()));

    const auto stunned = with({true});
    CHECK(stunned.allows(KeyAction::INVENTORY)); // Menus stay usable.
    CHECK_FALSE(stunned.can_attack());
    CHECK_FALSE(stunned.can_use_skill());

    OwnerAilments::State sealed;
    sealed.seal = true;
    CHECK(with(sealed).can_attack());
    CHECK_FALSE(with(sealed).can_use_skill());

    OwnerAilments::State weak;
    weak.weaken = true;
    CHECK_FALSE(with(weak).allows(KeyAction::JUMP));
    CHECK(with(weak).allows(KeyAction::LEFT));

    OwnerAilments::State confused;
    confused.confuse = true;
    CHECK(with(confused).remap(KeyAction::LEFT) == KeyAction::RIGHT);
    CHECK(with(confused).remap(KeyAction::RIGHT) == KeyAction::LEFT);
    CHECK(with(confused).remap(KeyAction::JUMP) == KeyAction::JUMP);

    OwnerAilments::State seduced;
    seduced.seduce = -1;
    CHECK(with(seduced).forced_walk() == KeyAction::LEFT);
    CHECK_FALSE(with(seduced).allows(KeyAction::RIGHT));
    CHECK_FALSE(with(seduced).allows(KeyAction::JUMP));
    CHECK(with(seduced).can_attack());
    seduced.seduce = 1;
    CHECK(with(seduced).forced_walk() == KeyAction::RIGHT);
}

TEST_CASE("Slow cuts SPEED by its percentage within 0-100; Darkness keeps 80% accuracy")
{
    const auto slowed = [](int32_t x) {
        OwnerAilments::State s;
        s.slow = x;
        return with(s).speed(140);
    };
    CHECK(slowed(0) == 140);
    CHECK(slowed(80) == 28);
    CHECK(slowed(100) == 0);
    CHECK(slowed(150) == 0);
    CHECK(slowed(-20) == 140);

    OwnerAilments::State dark;
    dark.darkness = true;
    CHECK(with(dark).accuracy(100) == 80);
    CHECK(with(dark).accuracy(0) == 0);
    CHECK(with({}).accuracy(100) == 100);
}

TEST_CASE("Field mob statuses become buffs; only weapon attack up feeds the touch attack")
{
    kitty_game_v1_MobStatus statuses[] = {
        {kitty_game_v1_MobStatusKind_MOB_STATUS_KIND_WEAPON_ATTACK_UP, 150, 100},
        {kitty_game_v1_MobStatusKind_MOB_STATUS_KIND_SPEED, -12, 2101003},
    };
    kitty_game_v1_FieldMob mob{};
    mob.statuses = statuses;
    mob.statuses_count = 2;
    const auto buffs = combat_status::mob_buffs(mob);
    REQUIRE(buffs.size() == 2);
    CHECK((buffs[0].skill_id == 100 && buffs[0].value == 150 && buffs[0].weapon_attack));
    CHECK((buffs[1].skill_id == 2101003 && buffs[1].value == -12 && !buffs[1].weapon_attack));
    mob.statuses_count = 0;
    CHECK(combat_status::mob_buffs(mob).empty());

    using mob_buffs::touch_attack;
    CHECK(touch_attack(40, {}) == 40);
    CHECK(touch_attack(40, {{2101003, -12, false}}) == 40);
    CHECK(touch_attack(40, buffs) == 60);              // Type 100: 150%.
    CHECK(touch_attack(40, {{113, 50, true}}) == 20);  // The percentage range ends at 113.
    CHECK(touch_attack(40, {{150, 25, true}}) == 65);  // 150 adds.
    CHECK(touch_attack(40, {{150, -100, true}}) == 0); // Never below zero.
    CHECK(touch_attack(2'000'000'000, {{100, 1000, true}}) == INT32_MAX);
}

TEST_CASE("Battleship durability follows Cosmic's maximum, capped at the v83 slot")
{
    using combat_status::battleship_max_hp;
    using combat_status::battleship_spent;
    CHECK(battleship_max_hp(10, 120) == 4000);
    CHECK(battleship_max_hp(10, 130) == 6000);
    CHECK(battleship_max_hp(10, 70) == 4000);
    CHECK(battleship_max_hp(1000, 200) == 65535);
    CHECK(battleship_max_hp(0, 120) == 0);

    CHECK(battleship_spent(6000, 10, 130) == doctest::Approx(0.0f));
    CHECK(battleship_spent(5875, 10, 130) == doctest::Approx(125.0f / 6000));
    CHECK(battleship_spent(0, 10, 130) == doctest::Approx(1.0f));
    CHECK(battleship_spent(9000, 10, 130) == doctest::Approx(0.0f)); // Above the maximum.
    CHECK(battleship_spent(10, 0, 120) == doctest::Approx(0.0f));    // Unlearned: no gauge.
}
