#include "support/assets.h"
#include "support/render_capture.h"

#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Data/SkillData.h"
#include "client/Net/ActorStatePresenters.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <functional>
#include <vector>

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
}

using namespace jrc;
namespace state = jrc::actor_state;

namespace
{
    // Real Skill.wz art: Seduce (128) stands on the feet; Slow (126), Darkness (121) and Seal (120) sit above the head.
    constexpr int32_t SEDUCE = 128, SLOW = 126, DARKNESS = 121, SEAL = 120, COMBO = 1111002, ENERGY = 5110001, BIG_BANG = 2121001,
        GRENADE = 5201002, SILVER_HAWK = 3111005, PUPPET = 3111002, BEHOLDER = 1321007, POISON_MIST = 2111003,
        FLAME_GEAR = 12111005, SLASH = 1001005, OCTOPUS = 5211001;
    constexpr Point<int16_t> FEET{500, 300};

    struct SkillAssets
    {
        test_support::NxFile skill{"Skill.nx", nl::nx::skill};
    };

    void run(int32_t ms, const std::function<void()>& step)
    {
        for (int32_t t = 0; t < ms; t += Constants::TIMESTEP) step();
    }

    kitty_game_v1_PlayerAilment ailment(kitty_game_v1_AilmentKind kind, int32_t skill, uint32_t ms)
    {
        kitty_game_v1_PlayerAilment a{};
        a.kind = kind;
        a.mob_skill_id = skill;
        a.mob_skill_level = 1;
        a.remaining_ms = ms;
        return a;
    }

    kitty_game_v1_SummonState summon(int32_t oid, int32_t skill, int16_t x = 100, int16_t y = 200)
    {
        kitty_game_v1_SummonState s{};
        s.object_id = oid;
        s.owner_actor_id = 7;
        s.skill_id = skill;
        s.has_position = true;
        s.position = {x, y};
        return s;
    }

    // Flipped draws report mirrored bounds, so compare against both edges.
    bool covers(const Rectangle<int16_t>& bounds, Point<int16_t> point)
    {
        const auto [left, right] = std::minmax(bounds.l(), bounds.r());
        return left <= point.x() && point.x() <= right && bounds.t() <= point.y() && point.y() <= bounds.b();
    }

    std::vector<test_support::Draw> drawn(const std::function<void()>& draw)
    {
        test_support::draws.clear();
        draw();
        return test_support::draws;
    }
}

TEST_CASE("Ailments show the mob skill art at the head or feet until they expire")
{
    SkillAssets assets;
    ActorAuras auras;
    const kitty_game_v1_PlayerAilment list[] = {
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SEDUCE, SEDUCE, 400),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_DARKNESS, DARKNESS, 2000)};
    state::show_ailments(auras, list, 2);
    CHECK(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SEDUCE));
    CHECK(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_DARKNESS));

    // Seduce's art is anchored on the feet and Darkness's on the head; both show over the upper body.
    auto draws = drawn([&] { auras.draw(FEET, 1.0f); });
    REQUIRE(draws.size() == 2);
    for (const auto& draw : draws)
    {
        CHECK(draw.bounds.b() < FEET.y() - 40);
        CHECK(draw.bounds.b() > FEET.y() - 120);
    }

    run(400, [&] { auras.update(); });
    CHECK_FALSE(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SEDUCE));
    CHECK(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_DARKNESS));

    // Each change replaces the whole list.
    state::show_ailments(auras, nullptr, 0);
    CHECK(drawn([&] { auras.draw(FEET, 1.0f); }).empty());
}

TEST_CASE("Ailments without a kind, art or time show nothing")
{
    SkillAssets assets;
    ActorAuras auras;
    const kitty_game_v1_PlayerAilment list[] = {
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_UNSPECIFIED, SLOW, 1000),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_STUN, 999, 1000),
        ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SEAL, SEAL, 0)};
    state::show_ailments(auras, list, 3);
    CHECK_FALSE(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_UNSPECIFIED));
    CHECK_FALSE(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_STUN));
    CHECK_FALSE(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SEAL));
    CHECK(drawn([&] { auras.draw(FEET, 1.0f); }).empty());
}

TEST_CASE("Combo orbs follow the orb count and clear on absence, zero time or expiry")
{
    SkillAssets assets;
    ActorAuras auras;
    kitty_game_v1_ComboSkillState combo{COMBO, 30, 3, 5, 1000, 1};
    state::show_combo(auras, &combo);
    CHECK(auras.orbs() == 3);
    CHECK(drawn([&] { auras.draw(FEET, 1.0f); }).size() == 3);

    combo.orbs = 9; // More than the art holds.
    state::show_combo(auras, &combo);
    CHECK(auras.orbs() == 5);

    combo.orbs = 0;
    state::show_combo(auras, &combo);
    CHECK(auras.orbs() == 0);

    combo.orbs = 2;
    state::show_combo(auras, &combo);
    state::show_combo(auras, nullptr);
    CHECK(auras.orbs() == 0);

    combo.remaining_ms = 0;
    state::show_combo(auras, &combo);
    CHECK(auras.orbs() == 0);

    combo.remaining_ms = 100;
    state::show_combo(auras, &combo);
    run(100, [&] { auras.update(); });
    CHECK(auras.orbs() == 0);

    combo.skill_id = SLASH; // No orb art.
    combo.remaining_ms = 1000;
    state::show_combo(auras, &combo);
    CHECK(auras.orbs() == 0);
}

TEST_CASE("Energy charge shows its aura only while fully charged")
{
    SkillAssets assets;
    ActorAuras auras;
    kitty_game_v1_EnergyChargeState charge{ENERGY, 20, 4000, 0, 0};
    state::show_energy(auras, &charge);
    CHECK_FALSE(auras.has(ActorAuras::ENERGY));

    charge.value = 15000;
    charge.remaining_ms = 200;
    state::show_energy(auras, &charge);
    CHECK(auras.has(ActorAuras::ENERGY));
    run(200, [&] { auras.update(); });
    CHECK_FALSE(auras.has(ActorAuras::ENERGY));

    state::show_energy(auras, &charge);
    state::show_energy(auras, nullptr);
    CHECK_FALSE(auras.has(ActorAuras::ENERGY));

    charge.skill_id = SLASH;
    state::show_energy(auras, &charge);
    CHECK_FALSE(auras.has(ActorAuras::ENERGY));
}

TEST_CASE("A spawned actor shows its status, the owner's ailments are left to OwnerSkills")
{
    SkillAssets assets;
    kitty_game_v1_PlayerAilment slow = ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW, SLOW, 3000);
    kitty_game_v1_FieldActor actor{};
    actor.ailments = &slow;
    actor.ailments_count = 1;
    actor.has_combo = true;
    actor.combo = {COMBO, 30, 2, 5, 3000, 1};
    actor.has_energy_charge = true;
    actor.energy_charge = {ENERGY, 20, 15000, 3000, 1};

    ActorAuras other, owner;
    state::show_actor(other, actor, true);
    state::show_actor(owner, actor, false);
    CHECK(other.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW));
    CHECK_FALSE(owner.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW));
    CHECK(other.orbs() == 2);
    CHECK(owner.has(ActorAuras::ENERGY));

    // A later spawn without status shows none.
    state::show_actor(other, kitty_game_v1_FieldActor{}, true);
    CHECK_FALSE(other.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW));
    CHECK(other.orbs() == 0);
    CHECK_FALSE(other.has(ActorAuras::ENERGY));
}

TEST_CASE("A held charge poses and loops its keydown art until released or cancelled")
{
    SkillAssets assets;
    ActorAuras auras;
    kitty_game_v1_ChargedSkill charged{};
    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_HELD;
    charged.skill_id = BIG_BANG;
    CHECK(state::show_charge(auras, charged) == "dash");
    CHECK(auras.has(ActorAuras::CHARGE));
    run(5000, [&] { auras.update(); }); // Held until the server ends it.
    CHECK(auras.has(ActorAuras::CHARGE));

    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_UNSPECIFIED;
    CHECK(state::show_charge(auras, charged).empty());
    CHECK(auras.has(ActorAuras::CHARGE));

    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_CANCELLED;
    CHECK(state::show_charge(auras, charged).empty());
    CHECK_FALSE(auras.has(ActorAuras::CHARGE));

    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_HELD;
    charged.skill_id = GRENADE;
    CHECK(state::show_charge(auras, charged) == "dash");
    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_RELEASED;
    state::show_charge(auras, charged);
    CHECK_FALSE(auras.has(ActorAuras::CHARGE));

    charged.phase = kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_HELD;
    charged.skill_id = SLASH; // No charge art.
    CHECK(state::show_charge(auras, charged).empty());
    CHECK_FALSE(auras.has(ActorAuras::CHARGE));
}

TEST_CASE("Clearing ailments keeps the other auras")
{
    SkillAssets assets;
    ActorAuras auras;
    const auto slow = ailment(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW, SLOW, 3000);
    state::show_ailments(auras, &slow, 1);
    kitty_game_v1_EnergyChargeState charge{ENERGY, 20, 15000, 3000, 1};
    state::show_energy(auras, &charge);
    auras.clear_ailments();
    CHECK_FALSE(auras.has(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW));
    CHECK(auras.has(ActorAuras::ENERGY));
    auras.clear();
    CHECK_FALSE(auras.has(ActorAuras::ENERGY));
}

TEST_CASE("Summons play their spawn, attack and death poses from Skill.wz")
{
    SkillAssets assets;
    MapSummons summons;
    const auto hawk = summon(40, SILVER_HAWK);
    state::change_summon(summons, hawk, kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, true);
    CHECK(summons.pose(40) == "summoned");
    run(3000, [&] { summons.update(); });
    CHECK(summons.pose(40) == "stand");

    state::change_summon(summons, hawk, kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK, false, true);
    CHECK(summons.pose(40) == "attack1");
    run(3000, [&] { summons.update(); });
    CHECK(summons.pose(40) == "stand");

    // The hawk has no hit pose and keeps standing.
    state::change_summon(summons, hawk, kitty_game_v1_SummonAction_SUMMON_ACTION_HIT, false, true);
    CHECK(summons.pose(40) == "stand");

    // Drawn at its field position plus the view offset; the hawk hovers above that point.
    const auto draws = drawn([&] { summons.draw(10, 20, 1.0f); });
    REQUIRE(draws.size() == 1);
    const auto& bounds = draws.front().bounds;
    CHECK(covers(bounds, {110, bounds.t()}));
    CHECK(bounds.b() < 210);
    CHECK(bounds.b() > 0);

    state::change_summon(summons, hawk, kitty_game_v1_SummonAction_SUMMON_ACTION_REMOVE, true, true);
    CHECK(summons.pose(40) == "die");
    // A dying summon ignores later moves.
    state::change_summon(summons, summon(40, SILVER_HAWK, 300), kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK, false, true);
    CHECK(summons.pose(40) == "die");
    run(5000, [&] { summons.update(); });
    CHECK_FALSE(summons.contains(40));
}

TEST_CASE("Summons idle by movement and late joiners see them without the spawn pose")
{
    SkillAssets assets;
    MapSummons summons;
    auto hawk = summon(41, SILVER_HAWK);
    hawk.movement = 3;
    state::change_summon(summons, hawk, kitty_game_v1_SummonAction_SUMMON_ACTION_UNSPECIFIED, false, false);
    CHECK(summons.pose(41) == "fly");

    auto beholder = summon(42, BEHOLDER);
    beholder.moving = true;
    state::change_summon(summons, beholder, kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, false);
    CHECK(summons.pose(42) == "move");
    beholder.moving = false;
    state::change_summon(summons, beholder, kitty_game_v1_SummonAction_SUMMON_ACTION_UNSPECIFIED, false, false);
    CHECK(summons.pose(42) == "stand");

    // The puppet has a hit pose.
    state::change_summon(summons, summon(43, PUPPET), kitty_game_v1_SummonAction_SUMMON_ACTION_HIT, false, true);
    CHECK(summons.pose(43) == "hit");
    CHECK(summons.size() == 3);
}

TEST_CASE("Summon removals of unknown or artless summons end at once")
{
    SkillAssets assets;
    MapSummons summons;
    state::change_summon(summons, summon(50, SILVER_HAWK), kitty_game_v1_SummonAction_SUMMON_ACTION_REMOVE, true, true);
    CHECK_FALSE(summons.contains(50));

    state::change_summon(summons, summon(51, SLASH), kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, true);
    CHECK(summons.contains(51));
    CHECK(summons.pose(51).empty());
    CHECK(drawn([&] { summons.draw(0, 0, 1.0f); }).empty());
    state::change_summon(summons, summon(51, SLASH), kitty_game_v1_SummonAction_SUMMON_ACTION_REMOVE, true, true);
    CHECK_FALSE(summons.contains(51));

    state::change_summon(summons, summon(52, SILVER_HAWK), kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, true);
    summons.clear();
    CHECK(summons.size() == 0);
}

TEST_CASE("A summon's projectile draws its ball art at the projectile until it lands")
{
    SkillAssets assets;
    MapSummons summons;
    auto octopus = summon(60, OCTOPUS);
    state::change_summon(summons, octopus, kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, false);
    CHECK_FALSE(summons.has_ball(60));
    CHECK(drawn([&] { summons.draw(10, 20, 1.0f); }).size() == 1);

    octopus.has_projectile = true;
    octopus.projectile.has_position = true;
    octopus.projectile.position = {400, 150};
    octopus.projectile.target_mob_object_id = 9;
    state::change_summon(summons, octopus, kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK, false, true);
    CHECK(summons.has_ball(60));
    const auto draws = drawn([&] { summons.draw(10, 20, 1.0f); });
    REQUIRE(draws.size() == 2);
    CHECK(covers(draws.back().bounds, {410, draws.back().bounds.t()}));
    CHECK(draws.back().bounds.l() > 200); // Far from the summon at x 110.

    octopus.has_projectile = false;
    state::change_summon(summons, octopus, kitty_game_v1_SummonAction_SUMMON_ACTION_UNSPECIFIED, false, false);
    CHECK_FALSE(summons.has_ball(60));
    CHECK(drawn([&] { summons.draw(10, 20, 1.0f); }).size() == 1);
    CHECK_FALSE(summons.has_ball(61)); // Unknown summon.
}

TEST_CASE("Ground areas tile their bounds until removed or expired")
{
    SkillAssets assets;
    MapAreas areas;
    kitty_game_v1_PlayerAreaChanged change{};
    change.which_change = kitty_game_v1_PlayerAreaChanged_spawned_tag;
    auto& mist = change.change.spawned;
    mist = {60, 7, POISON_MIST, 1, true, {0, 0}, true, {-110, -82}, true, {110, 83}, true, 0, 300, true};
    state::change_area(areas, change);
    REQUIRE(areas.contains(60));
    CHECK(areas.tiles(60) > 1);
    const auto draws = drawn([&] { areas.draw(0, 0, 1.0f); });
    CHECK(draws.size() == areas.tiles(60));
    for (const auto& draw : draws)
        CHECK(Rectangle<int16_t>(-200, 200, -170, 170).contains(
            {static_cast<int16_t>((draw.bounds.l() + draw.bounds.r()) / 2), static_cast<int16_t>((draw.bounds.t() + draw.bounds.b()) / 2)}));

    run(300, [&] { areas.update(); });
    CHECK_FALSE(areas.contains(60));

    mist.object_id = 61;
    mist.skill_id = FLAME_GEAR;
    mist.remaining_ms = 1000;
    state::change_area(areas, change);
    CHECK(areas.tiles(61) == 1);

    change.which_change = kitty_game_v1_PlayerAreaChanged_removed_object_id_tag;
    change.change.removed_object_id = 99; // Unknown.
    state::change_area(areas, change);
    CHECK(areas.size() == 1);
    change.change.removed_object_id = 61;
    state::change_area(areas, change);
    CHECK(areas.size() == 0);
}

TEST_CASE("Ground areas without time or art add no tiles")
{
    SkillAssets assets;
    MapAreas areas;
    kitty_game_v1_PlayerArea area{60, 7, POISON_MIST, 1, true, {0, 0}, true, {-110, -82}, true, {110, 83}, true, 0, 0, true};
    state::add_area(areas, area);
    CHECK_FALSE(areas.contains(60));

    area.remaining_ms = 1000;
    area.skill_id = SLASH;
    state::add_area(areas, area);
    CHECK(areas.contains(60));
    CHECK(areas.tiles(60) == 0);
}

TEST_CASE("Grenades follow checkpoints and explode where they land")
{
    SkillAssets assets;
    MapGrenades grenades;
    kitty_game_v1_ProjectileChanged change{};
    change.which_change = kitty_game_v1_ProjectileChanged_checkpoint_tag;
    change.change.checkpoint = {70, 7, GRENADE, 10, true, {100, 100}, 300, -200, true, 30};
    state::change_grenade(grenades, change);
    CHECK(grenades.contains(70));
    change.change.checkpoint.position = {150, 120};
    state::change_grenade(grenades, change);
    auto draws = drawn([&] { grenades.draw(0, 0, 1.0f); });
    REQUIRE(draws.size() == 1);
    CHECK(covers(draws.front().bounds, {150, 120}));

    change.which_change = kitty_game_v1_ProjectileChanged_detonated_tag;
    change.change.detonated = {70, 7, GRENADE, 10, true, {160, 140}, 0, 0, true, 60};
    state::change_grenade(grenades, change);
    CHECK_FALSE(grenades.contains(70));
    CHECK(grenades.explosions() == 1);
    run(5000, [&] { grenades.update(); });
    CHECK(grenades.explosions() == 0);

    // A removal without impact shows no explosion; an unknown removal changes nothing.
    change.which_change = kitty_game_v1_ProjectileChanged_checkpoint_tag;
    change.change.checkpoint.object_id = 71;
    state::change_grenade(grenades, change);
    change.which_change = kitty_game_v1_ProjectileChanged_removed_object_id_tag;
    change.change.removed_object_id = 72;
    state::change_grenade(grenades, change);
    CHECK(grenades.contains(71));
    change.change.removed_object_id = 71;
    state::change_grenade(grenades, change);
    CHECK_FALSE(grenades.contains(71));
    CHECK(grenades.explosions() == 0);
}

TEST_CASE("A new field clears every skill object")
{
    SkillAssets assets;
    MapSkillObjects objects;
    state::change_summon(objects.summons, summon(40, SILVER_HAWK), kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN, false, true);
    objects.areas.add(60, SkillData::source(POISON_MIST)["tile"], {-100, 100, -50, 50}, 1000);
    objects.grenades.checkpoint({70, GRENADE, {0, 0}, false});
    objects.grenades.detonate({71, GRENADE, {0, 0}, false});
    CHECK_FALSE(drawn([&] { objects.draw(0, 0, 1.0f); }).empty());
    objects.clear();
    CHECK(objects.summons.size() == 0);
    CHECK(objects.areas.size() == 0);
    CHECK_FALSE(objects.grenades.contains(70));
    CHECK(objects.grenades.explosions() == 0);
}

TEST_CASE("A mob's poison mist tiles its MobSkill.img level art and artless mob areas draw none")
{
    SkillAssets assets;
    MapAreas areas;
    kitty_game_v1_PlayerArea mist{62, 0, 131, 1, true, {0, 0}, true, {-50, -160}, true, {300, 40}, true, 0, 10000, true, 30};
    state::add_area(areas, mist);
    REQUIRE(areas.contains(62));
    CHECK(areas.tiles(62) > 1);
    CHECK(drawn([&] { areas.draw(0, 0, 1.0f); }).size() == areas.tiles(62));

    mist.skill_id = 120; // Seal has no tile art.
    state::add_area(areas, mist);
    CHECK(areas.contains(62));
    CHECK(areas.tiles(62) == 0);

    mist.skill_id = 131;
    mist.level = 99; // An unknown level draws nothing rather than another level's art.
    state::add_area(areas, mist);
    CHECK(areas.tiles(62) == 0);
}
