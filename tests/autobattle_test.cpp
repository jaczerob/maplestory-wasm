#include "support/assets.h"
#include "support/map_fixture.h"
#include "client/Gameplay/AutoBattle.h"
#include "client/Gameplay/Combat/Combat.h"
#include "client/Data/SkillData.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/Messages.h"
#include "client/Net/InventoryCommands.h"
#include "client/Net/Mounts.h"
#include "client/Net/Reactors.h"
#include "client/Net/Seating.h"
#include "client/Net/TypedField.h"
#include "nlnx/nx.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <thread>
#include <tuple>

namespace
{
    using namespace jrc;
    // Skills (0 for a basic attack) and items the player asked the server to use, in order.
    std::vector<int> used_skills, used_items;

    void clear_commands()
    {
        used_skills.clear();
        used_items.clear();
    }

    struct Assets
    {
        test_support::NxFile character{"Character.nx", nl::nx::character};
        test_support::NxFile item{"Item.nx", nl::nx::item};
        test_support::NxFile skill{"Skill.nx", nl::nx::skill};
        test_support::NxFile strings{"String.nx", nl::nx::string};
        test_support::NxFile mob{"Mob.nx", nl::nx::mob};
        test_support::NxFile ui{"UI.nx", nl::nx::ui};
        Assets() { Char::init(); clear_commands(); }
    };

    CharEntry entry(int job = 100, int weapon = 1302000)
    {
        CharEntry result{};
        result.cid = 1;
        result.stats.name = "AutoBattle";
        for (auto stat : {Maplestat::HP, Maplestat::MAXHP, Maplestat::MP, Maplestat::MAXMP})
            result.stats.stats[stat] = 100;
        result.stats.stats[Maplestat::LEVEL] = 30;
        result.stats.stats[Maplestat::JOB] = job;
        result.stats.stats[Maplestat::STR] = 60;
        result.stats.stats[Maplestat::DEX] = 20;
        result.look.faceid = 20000;
        result.look.hairid = 30000;
        result.look.equips = {{5, 1040002}, {6, 1060002}, {7, 1072001}, {11, weapon}};
        return result;
    }

    struct BattleWorld
    {
        test_support::MapFixture fixture;
        Physics physics;
        MapInfo map;
        Player player;
        MapMobs mobs;
        MapChars chars;
        MapReactors reactors;
        Combat combat;
        Keyboard keyboard;
        AutoBattle autobattle;

        BattleWorld(std::vector<test_support::MapNode> floors = {test_support::foothold(1, 0, 400, 600, 400)},
            std::vector<test_support::MapNode> ropes = {}, int job = 100, int weapon = 1302000)
            : fixture(std::move(floors), std::move(ropes)), physics(fixture.root()["foothold"]),
              map(fixture.root(), physics.get_fht().get_walls(), physics.get_fht().get_borders()),
              player(entry(job, weapon)), combat(player, chars, mobs, reactors, physics)
        {
            player.recalc_stats(false);
            player.respawn({60, 400}, false);
            for (int i = 0; i < 4; ++i)
                player.update(physics);
        }

        void spawn(int oid, int x, int y, uint16_t fh = 1)
        {
            mobs.spawn(MobSpawn(oid, 100100, 0, 4, fh, false, 0, {static_cast<int16_t>(x), static_cast<int16_t>(y)}));
            mobs.update(physics);
        }

        void bind(int slot, int skill)
        {
            keyboard.assign(keyboard.get_quickslots()[slot], KeyType::SKILL, skill);
            player.get_skills().set_skill(skill, 1, 20, 0);
        }

        void potion(int quickslot, int inventory_slot, int item, int count = 3)
        {
            keyboard.assign(keyboard.get_quickslots()[quickslot], KeyType::ITEM, item);
            player.get_inventory().add_item(InventoryType::USE, inventory_slot, item, false, -1, count, "", 0);
        }

        void tick(int count = 1, int threshold = 50)
        {
            for (int i = 0; i < count; ++i)
                tick_at(AutoBattle::Clock::now(), threshold);
        }

        void tick_at(AutoBattle::Clock::time_point now, int threshold = 50)
        {
            autobattle.update(player, combat, mobs, physics, map, keyboard, threshold, 50, now);
            player.update(physics);
        }
    };
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    UI::UI() : state(std::make_unique<UIStateNull>()), cursor_press_id(0), enabled(true), quitted(false) {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    void UI::disable() {}
    void UI::enable() {}
    Sound::Sound() : id(0) {}
    Sound::Sound(Name) : id(0) {}
    Sound::Sound(nl::node) : id(0) {}
    void Sound::play() const {}
    InChatMessage::InChatMessage(Messages::Type value) : type(value) {}
    ForbidSkillMessage::ForbidSkillMessage(SpecialMove::ForbidReason, Weapon::Type) : InChatMessage(Messages::NONE) {}
    void InChatMessage::drop() const { FAIL("Auto-battle attempted an unavailable skill"); }

    // The player's typed commands, recorded instead of sent.
    game::TypedField& game::TypedField::get()
    {
        static TypedField field;
        return field;
    }
    bool game::TypedField::melee() { used_skills.push_back(0); return true; }
    bool game::TypedField::attack(int32_t skill_id) { used_skills.push_back(skill_id); return true; }
    bool game::TypedField::hold(int32_t skill_id) { used_skills.push_back(skill_id); return true; }
    void game::TypedField::release_hold(int32_t) {}
    int32_t game::TypedField::pulse_due() { return 0; }
    void game::TypedField::teleport(int32_t skill_id, int32_t, int32_t) { used_skills.push_back(skill_id); }
    void game::TypedField::report(const PhysicsObject&, uint8_t, bool, uint32_t, bool) {}
    void game::TypedField::report_mob(int32_t, const PhysicsObject&, uint8_t, bool) {}
    void game::TypedField::request_mob_skill(int32_t, int32_t, int32_t) {}
    void game::TypedField::use_skill(int32_t skill_id) { used_skills.push_back(skill_id); }
    void inventory_commands::use(int16_t, int32_t item_id) { used_items.push_back(item_id); }
    void inventory_commands::equip(int16_t, Equipslot::Id, bool) {}
    bool mounts::dismount(int32_t) { return false; }
    void seating::chair(int32_t) {}
    void seating::stand() {}
    void reactors::hit(int32_t, int16_t, int32_t) {}
}

TEST_CASE("Auto-battle aliases and quick-slot selection ignore unrelated input")
{
    CHECK(AutoBattle::command("/autobattle"));
    CHECK(AutoBattle::command("/ab"));
    CHECK(AutoBattle::command("/AB"));
    CHECK_FALSE(AutoBattle::command("/abuse"));
    CHECK_FALSE(AutoBattle::command("hello /ab"));
    Keyboard keyboard;
    const auto keys = keyboard.get_quickslots();
    keyboard.assign(keys[0], KeyType::SKILL, 1001004);
    keyboard.assign(keys[1], KeyType::ITEM, 2000000);
    keyboard.assign(keys[2], KeyType::SKILL, 1001004);
    keyboard.assign(keys[3], KeyType::SKILL, 1001005);
    CHECK((AutoBattle::skills(keyboard) == std::vector<int32_t>{1001004, 1001005}));
    keyboard.assign(keys[0], KeyType::ITEM, 2000000);
    keyboard.assign(keys[2], KeyType::SKILL, 1001003);
    CHECK((AutoBattle::skills(keyboard) == std::vector<int32_t>{1001003, 1001005}));
    for (auto action : {KeyAction::LEFT, KeyAction::RIGHT, KeyAction::UP, KeyAction::DOWN, KeyAction::JUMP, KeyAction::ATTACK})
        CHECK(AutoBattle::manual_control(KeyType::ACTION, action));
    for (auto action : {KeyAction::RETURN, KeyAction::NPCCHAT, KeyAction::PICKUP})
        CHECK_FALSE(AutoBattle::manual_control(KeyType::ACTION, action));
    CHECK_FALSE(AutoBattle::manual_control(KeyType::MENU, KeyAction::INVENTORY));
}

TEST_CASE("Auto-battle includes saved quickslots beyond the visible editor")
{
    Keyboard keyboard;
    Keyboard::Quickslots keys(24, 30);
    REQUIRE(keyboard.set_quickslots(keys));
    keyboard.assign(keys[23], KeyType::SKILL, 1001004);
    CHECK((AutoBattle::skills(keyboard) == std::vector<int32_t>{1001004}));
}

TEST_CASE("Recovery includes zero mana and excludes full or disabled resources")
{
    CHECK(AutoBattle::needs_recovery(50, 100, 50));
    CHECK(AutoBattle::needs_recovery(49, 100, 50));
    CHECK_FALSE(AutoBattle::needs_recovery(51, 100, 50));
    CHECK(AutoBattle::needs_recovery(0, 100, 50));
    CHECK_FALSE(AutoBattle::needs_recovery(100, 100, 100));
    CHECK_FALSE(AutoBattle::needs_recovery(10, 100, 0));
    CHECK_FALSE(AutoBattle::needs_recovery(1, 0, 50));
}

TEST_CASE("Active skills track zero-value toggles and summon destruction")
{
    Assets assets;
    Player player(entry());
    player.give_buff({Buffstat::COMBO, 0, 1111002, 10000});
    CHECK(player.has_active_skill(1111002));
    player.cancel_buff(Buffstat::COMBO);
    CHECK_FALSE(player.has_active_skill(1111002));
    player.add_summon(10, 3111005);
    player.give_buff({Buffstat::SUMMON, 1, 3111005, 10000});
    CHECK(player.has_active_skill(3111005));
    player.remove_summon(999);
    CHECK(player.has_active_skill(3111005));
    player.remove_summon(10);
    CHECK_FALSE(player.has_active_skill(3111005));
}

TEST_CASE("The owner's ailments steer its keys, attacks, speed and accuracy")
{
    Assets assets;
    Player player(entry());
    const float walk = player.get_walkforce(), climb = player.get_climbforce();
    const int32_t accuracy = player.prepare_attack(false).accuracy;
    player.send_action(KeyAction::LEFT, true);
    CHECK(player.is_key_down(KeyAction::LEFT));

    OwnerAilments::State state;
    state.confuse = true;
    player.get_ailments().set(state);
    CHECK(player.is_key_down(KeyAction::RIGHT)); // The held left key walks right.
    CHECK_FALSE(player.is_key_down(KeyAction::LEFT));

    state = {};
    state.stun = true;
    player.get_ailments().set(state);
    CHECK_FALSE(player.is_key_down(KeyAction::LEFT));
    CHECK_FALSE(player.can_attack());

    state = {};
    state.seduce = 1;
    player.get_ailments().set(state);
    CHECK(player.is_key_down(KeyAction::RIGHT)); // Seduce holds the walk toward its caster.
    CHECK_FALSE(player.is_key_down(KeyAction::LEFT));

    state = {};
    state.slow = 50;
    state.darkness = true;
    player.get_ailments().set(state);
    CHECK(player.get_walkforce() < walk);
    CHECK(player.get_climbforce() < climb);
    CHECK(player.prepare_attack(false).accuracy == accuracy * 80 / 100);

    player.get_ailments().set({});
    CHECK(player.is_key_down(KeyAction::LEFT));
    CHECK(player.get_walkforce() == doctest::Approx(walk));
    CHECK(player.prepare_attack(false).accuracy == accuracy);
}

TEST_CASE("Server cooldowns expire and can be cancelled")
{
    Assets assets;
    Player player(entry());
    CHECK_FALSE(player.has_cooldown(1001004));
    player.add_cooldown(1001004, 1);
    CHECK(player.has_cooldown(1001004));
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    CHECK_FALSE(player.has_cooldown(1001004));
    player.add_cooldown(1001004, 10);
    player.add_cooldown(1001004, 0);
    CHECK_FALSE(player.has_cooldown(1001004));
}

TEST_CASE("Auto-battle falls back to a basic attack when mana or cooldown blocks skills")
{
    Assets assets;
    for (bool cooldown : {false, true})
    {
        BattleWorld world;
        world.bind(0, 1001004);
        world.spawn(10, 95, 400);
        if (cooldown)
            world.player.add_cooldown(1001004, 10);
        else
            world.player.get_stats().set_stat(Maplestat::MP, 0);
        REQUIRE(world.autobattle.toggle(world.player));
        clear_commands();
        world.tick();
        CHECK((used_skills == std::vector<int>{0}));
    }
}

TEST_CASE("Quick-slot attack rotation advances rather than starving the second skill")
{
    Assets assets;
    BattleWorld world;
    world.bind(0, 1001004);
    world.bind(1, 1001005);
    world.spawn(10, 95, 400);
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    world.tick();
    REQUIRE((used_skills == std::vector<int>{1001004}));
    for (int i = 0; i < 200; ++i)
        world.player.update(world.physics);
    std::this_thread::sleep_for(std::chrono::milliseconds(130));
    world.tick();
    CHECK((used_skills == std::vector<int>{1001004, 1001005}));
}

TEST_CASE("Active buffs are skipped and missing buffs are cast")
{
    Assets assets;
    BattleWorld world;
    world.bind(0, 1001003);
    world.player.give_buff({Buffstat::WDEF, 2, 1001003, 10000});
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    world.tick();
    CHECK(used_skills.empty());
    world.player.cancel_buff(Buffstat::WDEF);
    world.tick();
    CHECK((used_skills == std::vector<int>{1001003}));
}

TEST_CASE("Heal casts through the attack protocol only below the configured threshold")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400)}, {}, 230, 1372005);
    world.bind(0, 2301002);
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    world.player.get_stats().set_stat(Maplestat::HP, 51);
    world.tick();
    CHECK(used_skills.empty());
    world.player.get_stats().set_stat(Maplestat::HP, 50);
    world.tick();
    CHECK((used_skills == std::vector<int>{2301002}));
}

TEST_CASE("Recovery prefers a quick-slot heal and falls back to an HP potion when mana is empty")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400)}, {}, 230, 1372005);
    world.potion(0, 1, 2000000);
    world.bind(1, 2301002);
    world.player.get_stats().set_stat(Maplestat::HP, 30);
    SUBCASE("usable heal takes priority over the earlier potion binding")
    {
        REQUIRE(world.autobattle.toggle(world.player));
        clear_commands();
        world.tick();
        CHECK((used_skills == std::vector<int>{2301002}));
        CHECK(used_items.empty());
    }
    SUBCASE("no mana uses the potion")
    {
        world.player.get_stats().set_stat(Maplestat::MP, 0);
        REQUIRE(world.autobattle.toggle(world.player));
        clear_commands();
        world.tick();
        CHECK(used_skills.empty());
        CHECK((used_items == std::vector<int>{2000000}));
    }
}

TEST_CASE("Potion recovery waits for both inventory and stat updates before using another")
{
    Assets assets;
    BattleWorld world;
    world.potion(0, 1, 2000000);
    world.keyboard.assign(world.keyboard.get_quickslots()[1], KeyType::ITEM, 2000000);
    world.player.get_stats().set_stat(Maplestat::HP, 50);
    REQUIRE(world.autobattle.toggle(world.player));
    const auto now = AutoBattle::Clock::now();
    clear_commands();
    world.tick_at(now);
    world.tick_at(now + std::chrono::seconds(1));
    CHECK((used_items == std::vector<int>{2000000}));
    world.player.get_inventory().modify(InventoryType::USE, 1, Inventory::CHANGECOUNT, 2, Inventory::MOVE_NONE);
    world.tick_at(now + std::chrono::milliseconds(1100));
    CHECK(used_items.size() == 1);
    world.player.get_stats().set_stat(Maplestat::HP, 80);
    world.tick_at(now + std::chrono::milliseconds(1200));
    world.player.get_stats().set_stat(Maplestat::HP, 50);
    world.tick_at(now + std::chrono::milliseconds(1300));
    CHECK((used_items == std::vector<int>{2000000, 2000000}));
    world.tick_at(now + std::chrono::milliseconds(4299));
    CHECK(used_items.size() == 2);
    world.tick_at(now + std::chrono::milliseconds(4300));
    CHECK(used_items.size() == 3);
}

TEST_CASE("Mana recovery supports zero MP, mixed potions, and skips absent or unrelated bindings")
{
    Assets assets;
    BattleWorld world;
    world.potion(0, 1, 2030000);
    world.keyboard.assign(world.keyboard.get_quickslots()[1], KeyType::ITEM, 2000000);
    world.potion(2, 2, 2000003);
    world.player.get_stats().set_stat(Maplestat::MP, 0);
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    SUBCASE("empty mana uses the available MP potion without needing monsters")
    {
        world.tick();
        CHECK((used_items == std::vector<int>{2000003}));
    }
    SUBCASE("a percentage potion restores both resources once")
    {
        world.potion(1, 3, 2000004);
        world.player.get_stats().set_stat(Maplestat::HP, 30);
        world.tick();
        CHECK((used_items == std::vector<int>{2000004}));
    }
    SUBCASE("disabled thresholds use nothing")
    {
        world.autobattle.update(world.player, world.combat, world.mobs, world.physics, world.map, world.keyboard, 0, 0);
        CHECK(used_items.empty());
    }
    SUBCASE("dead or disabled auto-battle uses nothing")
    {
        world.autobattle.stop(world.player);
        world.tick();
        CHECK(used_items.empty());
        world.player.get_stats().set_stat(Maplestat::HP, 0);
        CHECK_FALSE(world.autobattle.toggle(world.player));
        world.tick();
        CHECK(used_items.empty());
    }
}

TEST_CASE("Auto-battle reaches upper platforms using normal player jump and rope controls")
{
    Assets assets;
    for (const bool rope : {false, true})
    {
        const int16_t y = rope ? 100 : 350;
        BattleWorld world({test_support::foothold(1, 0, 400, 600, 400), test_support::foothold(2, 180, y, 400, y)},
            rope ? std::vector<test_support::MapNode>{test_support::rope(1, 250, 100, 400)} : std::vector<test_support::MapNode>{});
        world.spawn(10, 300, y, 2);
        REQUIRE(world.autobattle.toggle(world.player));
        clear_commands();
        bool reached = false;
        for (int tick = 0; tick < 3000 && !reached; ++tick)
        {
            world.tick();
            reached = world.player.get_phobj().onground && world.player.get_phobj().fhid == 2;
        }
        CAPTURE(rope);
        CAPTURE(world.player.get_position().x());
        CAPTURE(world.player.get_position().y());
        CHECK(reached);
        world.autobattle.suspend(world.player);
        CHECK(world.autobattle.active());
        for (const auto key : {KeyAction::LEFT, KeyAction::RIGHT, KeyAction::UP, KeyAction::DOWN, KeyAction::JUMP})
            CHECK_FALSE(world.player.is_key_down(key));
        world.autobattle.stop(world.player);
        CHECK_FALSE(world.autobattle.active());
    }
}

TEST_CASE("Auto-battle keeps its target until death and skips unreachable monsters")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400), test_support::foothold(2, 200, 0, 400, 0)});
    world.player.respawn({300, 400}, false);
    world.player.update(world.physics);
    world.spawn(9, 300, 0, 2);
    world.spawn(10, 70, 400);
    world.spawn(11, 570, 400);
    REQUIRE(world.autobattle.toggle(world.player));
    world.tick();
    CHECK(world.player.is_key_down(KeyAction::LEFT));
    world.spawn(12, 340, 400);
    world.tick();
    CHECK(world.player.is_key_down(KeyAction::LEFT));
    world.mobs.remove(10, 0);
    clear_commands();
    world.tick();
    CHECK_FALSE(used_skills.empty());
    CHECK(world.player.getflip());
}

TEST_CASE("Auto-battle chooses the cheaper route instead of the geometrically closest mob")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400),
        test_support::foothold(2, 240, 150, 420, 150)}, {test_support::rope(1, 300, 150, 400)});
    world.player.respawn({300, 400}, false);
    world.player.update(world.physics);
    world.spawn(10, 300, 150, 2);
    world.spawn(11, 590, 400, 1);
    REQUIRE(world.autobattle.toggle(world.player));
    world.tick();
    CHECK(world.player.is_key_down(KeyAction::RIGHT));
    CHECK_FALSE(world.player.is_key_down(KeyAction::UP));
}

TEST_CASE("Auto-battle moves to an exact combat range after routing to a mob")
{
    Assets assets;
    for (const auto scenario : std::vector<std::tuple<int, int, int>>{
        {60, 400, 250}, {400, 400, 250}, {250, 250, 250}, {60, 400, 590}})
    {
        const int start_x = std::get<0>(scenario);
        const int start_y = std::get<1>(scenario);
        const int target_x = std::get<2>(scenario);
        CAPTURE(start_x);
        CAPTURE(start_y);
        CAPTURE(target_x);
        BattleWorld world;
        world.player.respawn({static_cast<int16_t>(start_x), static_cast<int16_t>(start_y)}, false);
        world.player.update(world.physics);
        world.spawn(10, target_x, 400);
        clear_commands();
        REQUIRE(world.autobattle.toggle(world.player));
        bool attacked = false;
        for (int tick = 0; tick < 1500 && !attacked; ++tick)
        {
            world.tick();
            attacked = !used_skills.empty();
        }
        CAPTURE(world.player.get_position().x());
        CAPTURE(world.player.get_position().y());
        CHECK(attacked);
        CHECK(world.combat.can_hit(0, 10));
    }
}

TEST_CASE("Auto-battle approaches basic attack range when a ranged skill is unusable")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400)}, {}, 220, 1372005);
    world.bind(0, 2201004);
    world.player.get_stats().set_stat(Maplestat::MP, 0);
    world.spawn(10, 350, 400);
    REQUIRE(world.combat.can_use_move(0));
    CHECK_FALSE(world.combat.can_use_move(2201004));
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    bool attacked = false;
    for (int tick = 0; tick < 1500 && !attacked; ++tick)
    {
        world.tick();
        attacked = !used_skills.empty();
    }
    CHECK(attacked);
    CHECK((used_skills == std::vector<int>{0}));
}

TEST_CASE("Auto-battle resumes climbing from midway and releases keys after stopping")
{
    Assets assets;
    for (const bool target_above : {true, false})
    {
        BattleWorld world({test_support::foothold(1, 0, 400, 600, 400),
            test_support::foothold(2, 180, 100, 420, 100)}, {test_support::rope(1, 250, 100, 400)});
        world.player.respawn({250, 250}, false);
        world.player.update(world.physics);
        world.player.set_ladder(world.map.findladder(world.player.get_position(), true));
        REQUIRE(world.player.is_climbing());
        world.spawn(10, target_above ? 300 : 500, target_above ? 100 : 400, target_above ? 2 : 1);
        REQUIRE(world.autobattle.toggle(world.player));
        bool reached = false;
        for (int tick = 0; tick < 1500 && !reached; ++tick)
        {
            world.tick();
            reached = !world.player.is_climbing() && world.player.get_phobj().onground &&
                world.player.get_phobj().fhid == (target_above ? 2 : 1);
        }
        CAPTURE(target_above);
        CHECK(reached);
        world.autobattle.stop(world.player);
        for (const auto key : {KeyAction::LEFT, KeyAction::RIGHT, KeyAction::UP, KeyAction::DOWN, KeyAction::JUMP})
            CHECK_FALSE(world.player.is_key_down(key));
    }
}

TEST_CASE("Auto-battle waits without moving on a rope when every target is unreachable")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 200, 400),
        test_support::foothold(2, 500, -100, 700, -100)}, {test_support::rope(1, 100, 100, 400)});
    world.player.respawn({100, 250}, false);
    world.player.update(world.physics);
    world.player.set_ladder(world.map.findladder(world.player.get_position(), true));
    REQUIRE(world.player.is_climbing());
    world.spawn(10, 600, -100, 2);
    REQUIRE(world.autobattle.toggle(world.player));
    world.tick();
    CHECK_FALSE(world.player.is_key_down(KeyAction::UP));
    CHECK_FALSE(world.player.is_key_down(KeyAction::DOWN));
}

TEST_CASE("Auto-battle executes gaps, drops, and hanging-rope exits with actual player physics")
{
    Assets assets;
    for (int scenario : {0, 1, 2})
    {
        std::vector<test_support::MapNode> floors;
        std::vector<test_support::MapNode> ropes;
        int16_t targetx = 300, targety = 400;
        if (scenario == 0)
            floors = {test_support::foothold(1, 0, 400, 150, 400), test_support::foothold(2, 200, 400, 450, 400)};
        else if (scenario == 1)
        {
            targety = 700;
            floors = {test_support::foothold(1, 0, 400, 500, 400), test_support::foothold(2, 0, 700, 500, 700)};
        }
        else
        {
            targetx = 400;
            targety = 130;
            floors = {test_support::foothold(1, 0, 400, 600, 400), test_support::foothold(2, 290, 130, 450, 130)};
            ropes = {test_support::rope(1, 250, 100, 360)};
        }
        BattleWorld world(std::move(floors), std::move(ropes));
        world.spawn(10, targetx, targety, 2);
        REQUIRE(world.autobattle.toggle(world.player));
        bool reached = false;
        for (int tick = 0; tick < 3000 && !reached; ++tick)
        {
            world.tick();
            reached = world.player.get_phobj().onground && world.player.get_phobj().fhid == 2;
        }
        CAPTURE(scenario);
        CAPTURE(world.player.get_position().x());
        CAPTURE(world.player.get_position().y());
        CHECK(reached);
    }
}

TEST_CASE("Auto-battle reaches and attacks a left upper tier in Map 50000")
{
    Assets assets;
    test_support::NxFile map_file("Map.nx", nl::nx::map);
    const nl::node map_node = nl::nx::map["Map"]["Map0"]["000050000.img"];
    REQUIRE(map_node);
    Physics physics(map_node["foothold"]);
    MapInfo map(map_node, physics.get_fht().get_walls(), physics.get_fht().get_borders());
    const uint16_t start_fh = 56, target_fh = 49;
    const Point<int16_t> start{682, -85}, target_position{550, -25};
    for (const int speed : {100, 140})
    {
        Player player(entry());
        player.recalc_stats(false);
        player.get_stats().set_total(Equipstat::SPEED, speed);
        MapMobs mobs;
        MapChars chars;
        MapReactors reactors;
        Combat combat(player, chars, mobs, reactors, physics);
        Keyboard keyboard;
        AutoBattle autobattle;
        Navigation navigation;
        navigation.reset(physics, map, player.get_walkforce(), player.get_jumpforce());
        auto route = navigation.route(start_fh, start, target_position);
        REQUIRE(route);
        player.respawn(start, false);
        for (int tick = 0; tick < 4; ++tick)
            player.update(physics);
        REQUIRE(player.get_phobj().fhid == start_fh);
        mobs.spawn(MobSpawn(10, 100100, 0, 4, target_fh, false, 0, target_position));
        mobs.update(physics);
        REQUIRE(autobattle.toggle(player));
        clear_commands();
        bool attacked = false;
        for (int tick = 0; tick < 3000 && !attacked; ++tick)
        {
            autobattle.update(player, combat, mobs, physics, map, keyboard, 0, 0);
            player.update(physics);
            attacked = player.get_phobj().onground && !player.is_climbing() && combat.can_hit(0, 10) &&
                !used_skills.empty();
        }
        CAPTURE(speed);
        CAPTURE(player.get_position().x());
        CAPTURE(player.get_position().y());
        CAPTURE(player.get_phobj().fhid);
        CAPTURE(mobs.is_alive(10));
        CAPTURE(combat.can_hit(0, 10));
        CHECK(attacked);
        CHECK(combat.can_hit(0, 10));
        CHECK_FALSE(used_skills.empty());
    }
}

TEST_CASE("Death stops auto-battle and an empty map leaves it enabled without attacking")
{
    Assets assets;
    BattleWorld world;
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    world.tick(10);
    CHECK(world.autobattle.active());
    CHECK(used_skills.empty());
    world.player.die();
    world.tick();
    CHECK_FALSE(world.autobattle.active());
    CHECK_FALSE(world.autobattle.toggle(world.player));
}

TEST_CASE("A ranged attack can target a monster across an unreachable gap")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 150, 400), test_support::foothold(2, 500, 400, 700, 400)},
        {}, 300, 1452000);
    world.player.respawn({140, 400}, false);
    world.player.update(world.physics);
    world.spawn(10, 510, 400, 2);
    Navigation nav;
    nav.reset(world.physics, world.map, world.player.get_walkforce(), world.player.get_jumpforce());
    CHECK_FALSE(nav.route(1, world.player.get_position(), {510, 400}));
    CHECK_FALSE(world.combat.can_use_move(0));
    world.player.get_inventory().add_item(InventoryType::USE, 1, 2060000, false, 0, 100, "", 0);
    world.player.get_inventory().recalc_stats(Weapon::BOW);
    REQUIRE(world.combat.can_use_move(0));
    REQUIRE(world.combat.can_hit(0, 10));
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    world.tick();
    CHECK((used_skills == std::vector<int>{0}));
}

TEST_CASE("Three Snails targeting matches its origin range and facing")
{
    Assets assets;
    BattleWorld world;
    world.bind(0, SkillId::THREE_SNAILS);
    world.player.set_direction(true);
    const auto origin = world.player.get_position();
    world.spawn(10, origin.x() + 301, origin.y());
    world.spawn(11, origin.x() + 300, origin.y());

    CHECK(world.combat.can_hit(SkillId::THREE_SNAILS, 11));
    CHECK_FALSE(world.combat.can_hit(SkillId::THREE_SNAILS, 10));

    Attack attack = world.player.prepare_attack(true);
    attack.skill = SkillId::THREE_SNAILS;
    attack.mobcount = 1;
    CHECK(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() + 300), origin.y()}));
    CHECK_FALSE(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() + 301), origin.y()}));
    CHECK(attack.can_target_mob_origin({origin.x(), static_cast<int16_t>(origin.y() + 120)}));
    CHECK_FALSE(attack.can_target_mob_origin({origin.x(), static_cast<int16_t>(origin.y() + 121)}));
    CHECK_FALSE(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() - 300), origin.y()}));
    attack.toleft = true;
    CHECK(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() - 300), origin.y()}));
    CHECK_FALSE(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() - 301), origin.y()}));
    CHECK_FALSE(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() + 300), origin.y()}));
    attack.toleft = false;

    attack.skill = 10001000;
    CHECK(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() + 300), origin.y()}));
    attack.skill = 20001000;
    CHECK(attack.can_target_mob_origin({static_cast<int16_t>(origin.x() + 300), origin.y()}));
    attack.skill = SkillId::THREE_SNAILS;
    const auto result = world.mobs.send_attack(attack);
    CHECK(result.damagelines.size() == 1);
    CHECK(result.damagelines.count(11) == 1);

    world.mobs.clear();
    world.player.set_direction(false);
    world.spawn(12, origin.x() - 20, origin.y());
    attack = world.player.prepare_attack(true);
    attack.skill = SkillId::THREE_SNAILS;
    attack.mobcount = 1;
    CHECK(world.mobs.send_attack(attack).damagelines.count(12) == 1);

    world.mobs.clear();
    world.spawn(13, origin.x() + 301, origin.y());
    CHECK_FALSE(world.combat.can_hit(SkillId::THREE_SNAILS, 13));
    attack.mobcount = 1;
    CHECK(world.mobs.send_attack(attack).damagelines.empty());
}

TEST_CASE("Active summons and zero-value toggles are not recast")
{
    Assets assets;
    for (const int32_t skill : {1321007, 1111002})
    {
        CAPTURE(skill);
        BattleWorld world({test_support::foothold(1, 0, 400, 600, 400)}, {}, skill == 1321007 ? 132 : 111);
        world.bind(0, skill);
        world.player.get_stats().set_stat(Maplestat::MP, 10000);
        if (skill == 1321007)
            world.player.add_summon(99, skill);
        else
            world.player.give_buff({Buffstat::COMBO, 0, skill, 10000});
        REQUIRE(world.autobattle.toggle(world.player));
        clear_commands();
        world.tick();
        CHECK(used_skills.empty());
        if (skill == 1321007)
            world.player.remove_summon(99);
        else
            world.player.cancel_buff(Buffstat::COMBO);
        Skill move(skill);
        CAPTURE(SkillData::get(skill).get_masterlevel());
        CAPTURE(world.player.can_use(move));
        REQUIRE(world.combat.can_use_move(skill));
        world.tick();
        CHECK((used_skills == std::vector<int>{skill}));
    }
}

TEST_CASE("Attacks across job families cancel manual automation and use attack commands")
{
    Assets assets;
    struct AttackCase { int skill; int job; int weapon; int ammo; };
    for (const auto row : std::vector<AttackCase>{{1001004, 100, 1302000, 0},
        {3001004, 300, 1452000, 2060000}, {3001005, 300, 1452000, 2060000},
        {4001334, 400, 1332000, 0}, {5001001, 500, 1482000, 0},
        {5001002, 500, 1482000, 0}, {5001003, 500, 1492000, 2330000},
        {5210000, 521, 1492000, 2330000},
        {2201004, 220, 1372005, 0}, {2301005, 230, 1372005, 0},
        {11001002, 1100, 1302000, 0}, {13001003, 1300, 1452000, 2060000}})
    {
        CAPTURE(row.skill);
        CHECK(SkillData::get(row.skill).is_attack());
        CHECK(AutoBattle::manual_control(KeyType::SKILL, row.skill));
        BattleWorld world({test_support::foothold(1, 0, 400, 600, 400)}, {}, row.job, row.weapon);
        world.bind(0, row.skill);
        if (row.ammo)
        {
            world.player.get_inventory().add_item(InventoryType::USE, 1, row.ammo, false, 0, 100, "", 0);
            world.player.get_inventory().recalc_stats(world.player.get_weapontype());
        }
        REQUIRE(world.combat.can_use_move(row.skill));
        clear_commands();
        REQUIRE(world.combat.use_move(row.skill));
        CHECK((used_skills == std::vector<int>{row.skill}));
    }
    for (const int skill : {1001003, 2101001, 2101003, 2111003, 3111005, 1321007, 1211003, 1111002, 4221006})
    {
        CAPTURE(skill);
        CHECK_FALSE(SkillData::get(skill).is_attack());
        CHECK_FALSE(AutoBattle::manual_control(KeyType::SKILL, skill));
    }
    CHECK_FALSE(SkillData::get(1000000).is_attack());
    CHECK(SkillData::get(1000000).is_passive());
}

TEST_CASE("A moving target cannot restart a committed jump run-up")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 600, 400), test_support::foothold(2, 180, 350, 500, 350)});
    world.spawn(10, 300, 350, 2);
    REQUIRE(world.autobattle.toggle(world.player));
    bool reached = false;
    for (int tick = 0; tick < 1500 && !reached; ++tick)
    {
        const int16_t x = tick % 2 ? 300 : 350;
        Movement movement(x, 350, 0, 0, 4, 1);
        movement.fh = 2;
        world.mobs.send_movement(10, {x, 350}, {movement});
        world.tick();
        reached = world.player.get_phobj().onground && world.player.get_phobj().fhid == 2;
    }
    CHECK(reached);
}

TEST_CASE("Local cast attempts cannot extend a blocked navigation step")
{
    Assets assets;
    BattleWorld world;
    world.bind(0, 1001003);
    world.spawn(10, 500, 400);
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    const auto start = AutoBattle::Clock::now();
    bool continued = false;
    for (int tick = 0; tick < 1500; ++tick)
    {
        world.player.set_position({60, 400});
        world.player.get_phobj().hspeed = 0;
        world.tick_at(start + std::chrono::milliseconds(tick * Constants::TIMESTEP));
        if (tick >= 1250 && world.player.is_key_down(KeyAction::RIGHT))
            continued = true;
    }
    CHECK(used_skills.size() >= 3);
    CHECK_FALSE(continued);
    CHECK(world.autobattle.active());
}

TEST_CASE("Oscillation cannot count as progress toward a waypoint")
{
    Assets assets;
    BattleWorld world;
    world.spawn(10, 500, 400);
    REQUIRE(world.autobattle.toggle(world.player));
    const auto start = AutoBattle::Clock::now();
    bool continued = false;
    for (int tick = 0; tick < 1400; ++tick)
    {
        const int16_t x = static_cast<int16_t>(60 + (tick / 400) * 3 + (tick % 2 ? 12 : 0));
        world.player.set_position({x, 400});
        world.player.get_phobj().hspeed = 0;
        world.tick_at(start + std::chrono::milliseconds(tick * Constants::TIMESTEP));
        if (tick >= 1250 && world.player.is_key_down(KeyAction::RIGHT))
            continued = true;
    }
    CHECK_FALSE(continued);
}

TEST_CASE("Steady progress allows a walk longer than the stall timeout")
{
    Assets assets;
    BattleWorld world({test_support::foothold(1, 0, 400, 3000, 400)});
    world.spawn(10, 2500, 400);
    REQUIRE(world.autobattle.toggle(world.player));
    clear_commands();
    const auto start = AutoBattle::Clock::now();
    for (int tick = 0; tick < 2000 && used_skills.empty(); ++tick)
        world.tick_at(start + std::chrono::milliseconds(tick * Constants::TIMESTEP));
    CHECK(world.player.get_position().x() > 2300);
    CHECK_FALSE(used_skills.empty());
}

TEST_CASE("A spawned character exists at once and a repeated spawn keeps one")
{
    using namespace jrc;
    MapChars chars;
    const auto look = entry().look;
    chars.spawn(CharSpawn(7, look, 30, 100, "Other", 4, {50, 400}));
    // State that arrives with the spawn (pets, chairs, mounts, tags) needs the character before the next update.
    REQUIRE(chars.get_char(7));
    chars.spawn(CharSpawn(7, look, 31, 100, "Other", 4, {90, 400}));
    CHECK(chars.get_chars()->size() == 1);
    CHECK_FALSE(chars.get_char(8));
    chars.remove(7);
    CHECK_FALSE(chars.get_char(7));
}
