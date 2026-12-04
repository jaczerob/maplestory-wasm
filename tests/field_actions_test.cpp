#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

// Tests read the pending point command, mark the typed field active and set the owner's shown item effect.
#define private public
#include "client/Character/Player.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Constants.h"
#include "client/Gameplay/ComboCounter.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UI.h"
#include "client/Net/FieldActions.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t OWNER = 7, OTHER = 8, ABSENT = 9, PINK_HEART = 5010000;

    // A sent command with the repeated grants it pointed to.
    struct Sent
    {
        ClientEnvelope cmd;
        std::vector<kitty_game_v1_AbilityPointGrant> grants;
    };
    std::vector<Sent> sent;
    // Presenter calls as (actor, what, value).
    std::vector<std::tuple<int32_t, std::string, int32_t>> shown;
    int disables = 0, enables = 0;
    uint64_t next_sequence = 0;
    bool send_ok = true;

    template <typename T>
    T& stand_in()
    {
        alignas(T) static unsigned char storage[sizeof(T)];
        return *reinterpret_cast<T*>(storage);
    }

    // Stand-in characters by actor ID; the owner is the stand-in player.
    alignas(Char) unsigned char other_storage[sizeof(Char)];
    Char* other() { return reinterpret_cast<Char*>(other_storage); }
    Char* actor(int32_t id) { return id == OWNER ? &stand_in<Player>() : id == OTHER ? other() : nullptr; }
    int32_t id_of(const Char* c) { return c == other() ? OTHER : OWNER; }

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            sent.clear();
            shown.clear();
            disables = enables = 0;
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.points_ = 0;
            field.owner_ = OWNER;
            stand_in<Player>().itemeffect_id = 0;
        }
    };

    ClientEnvelope only()
    {
        REQUIRE(sent.size() == 1);
        return sent.front().cmd;
    }

    kitty_game_v1_ActorEffect effect(int32_t actor_id, pb_size_t which)
    {
        kitty_game_v1_ActorEffect e{};
        e.actor_id = actor_id;
        e.which_effect = which;
        return e;
    }
}

// The seams and TypedField members run against a doubled socket, UI lock, stage and characters.
namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }

        uint64_t TypedField::send(ClientEnvelope& cmd)
        {
            Sent copy{cmd, {}};
            if (cmd.which_body == kitty_game_v1_ClientEnvelope_auto_assign_ability_points_tag) {
                const auto& grants = cmd.body.auto_assign_ability_points;
                copy.grants.assign(grants.grants, grants.grants + grants.grants_count);
            }
            sent.push_back(copy);
            return send_ok ? ++next_sequence : 0;
        }

        // TypedField.cpp keeps one point command pending and unlocks the UI when nothing was sent.
        void TypedField::points(ClientEnvelope& cmd)
        {
            points_ = active_ && !points_ ? send(cmd) : 0;
            if (!points_) UI::get().enable();
        }
    }

    void UI::disable() { ++disables; }
    void UI::enable() { ++enables; }

    Stage& Stage::get() { return stand_in<Stage>(); }
    Player& Stage::get_player() { return stand_in<Player>(); }
    Optional<Char> Stage::get_character(int32_t cid) { return actor(cid); }
    void Stage::show_character_effect(int32_t cid, CharEffect::Id effect)
    {
        shown.emplace_back(cid, "effect", static_cast<int32_t>(effect));
    }
    void Char::show_heal(int32_t amount) { shown.emplace_back(id_of(this), "heal", amount); }
    void Char::set_item_effect(int32_t item_id) { shown.emplace_back(id_of(this), "item_effect", item_id); }
}

TEST_CASE("Each job branch raises its primary stat, beginners and GMs have none")
{
    using field_actions::primary_stat;
    const std::pair<int32_t, Maplestat::Id> jobs[] = {
        {100, Maplestat::STR}, {132, Maplestat::STR}, {200, Maplestat::INT}, {232, Maplestat::INT},
        {300, Maplestat::DEX}, {322, Maplestat::DEX}, {400, Maplestat::LUK}, {422, Maplestat::LUK},
        {500, Maplestat::STR}, {512, Maplestat::STR}, {520, Maplestat::DEX}, {522, Maplestat::DEX},
        {1100, Maplestat::STR}, {1200, Maplestat::INT}, {1300, Maplestat::DEX}, {1400, Maplestat::LUK},
        {1500, Maplestat::STR}, {1512, Maplestat::STR}, {2100, Maplestat::STR}, {2112, Maplestat::STR}};
    for (const auto& [job, stat] : jobs)
    {
        CAPTURE(job);
        CHECK(primary_stat(job) == stat);
    }
    for (const int32_t job : {0, 1000, 2000, 900, 910, -100})
    {
        CAPTURE(job);
        CHECK(primary_stat(job) == Maplestat::LENGTH);
    }
}

TEST_CASE("AP targets map to their wire stats and other stats to none")
{
    using field_actions::ability_stat;
    CHECK(ability_stat(Maplestat::STR) == kitty_game_v1_AbilityStat_ABILITY_STAT_STRENGTH);
    CHECK(ability_stat(Maplestat::DEX) == kitty_game_v1_AbilityStat_ABILITY_STAT_DEXTERITY);
    CHECK(ability_stat(Maplestat::INT) == kitty_game_v1_AbilityStat_ABILITY_STAT_INTELLIGENCE);
    CHECK(ability_stat(Maplestat::LUK) == kitty_game_v1_AbilityStat_ABILITY_STAT_LUCK);
    CHECK(ability_stat(Maplestat::MAXHP) == kitty_game_v1_AbilityStat_ABILITY_STAT_MAX_HP);
    CHECK(ability_stat(Maplestat::MAXMP) == kitty_game_v1_AbilityStat_ABILITY_STAT_MAX_MP);
    for (const auto stat : {Maplestat::HP, Maplestat::LEVEL, Maplestat::AP, Maplestat::LENGTH})
        CHECK(ability_stat(stat) == kitty_game_v1_AbilityStat_ABILITY_STAT_UNSPECIFIED);
}

TEST_CASE("Auto-Assign sends every remaining AP to the primary stat as one grant and locks the UI")
{
    Fixture fixture;
    CHECK(field_actions::auto_assign(312, 5));
    const auto cmd = only();
    CHECK(cmd.which_body == kitty_game_v1_ClientEnvelope_auto_assign_ability_points_tag);
    REQUIRE(sent.front().grants.size() == 1);
    CHECK(sent.front().grants[0].stat == kitty_game_v1_AbilityStat_ABILITY_STAT_DEXTERITY);
    CHECK(sent.front().grants[0].amount == 5);
    CHECK(disables == 1);
    CHECK(enables == 0);
    CHECK(TypedField::get().points_ == 1);
}

TEST_CASE("Auto-Assign caps a grant at the wire's limit")
{
    Fixture fixture;
    CHECK(field_actions::auto_assign(110, 40'000));
    REQUIRE(sent.size() == 1);
    CHECK(sent.front().grants[0].amount == field_actions::MAX_GRANT);
    CHECK(sent.front().grants[0].stat == kitty_game_v1_AbilityStat_ABILITY_STAT_STRENGTH);
}

TEST_CASE("Auto-Assign sends nothing without AP or a primary stat and leaves the UI unlocked")
{
    Fixture fixture;
    CHECK_FALSE(field_actions::auto_assign(110, 0));
    CHECK_FALSE(field_actions::auto_assign(110, -3));
    CHECK_FALSE(field_actions::auto_assign(0, 5));
    CHECK_FALSE(field_actions::auto_assign(2000, 5));
    CHECK(sent.empty());
    CHECK(disables == 0);
}

TEST_CASE("Auto-Assign unlocks the UI when nothing could be sent")
{
    Fixture inactive;
    TypedField::get().active_ = false;
    CHECK_FALSE(field_actions::auto_assign(210, 3));
    CHECK(sent.empty());
    CHECK(enables == 1);

    Fixture closed;
    send_ok = false;
    CHECK_FALSE(field_actions::auto_assign(210, 3));
    CHECK(enables == 1);
}

TEST_CASE("A skill buff cancels by skill and an item buff by its positive item ID")
{
    Fixture fixture;
    field_actions::cancel_buff(1001003);
    auto cmd = only();
    CHECK(cmd.which_body == kitty_game_v1_ClientEnvelope_cancel_skill_buff_tag);
    CHECK(cmd.body.cancel_skill_buff.skill_id == 1001003);

    sent.clear();
    field_actions::cancel_buff(-2022179);
    cmd = only();
    CHECK(cmd.which_body == kitty_game_v1_ClientEnvelope_cancel_item_buff_tag);
    CHECK(cmd.body.cancel_item_buff.item_id == 2022179);
}

TEST_CASE("Buff cancels send nothing for no buff or an inactive field")
{
    Fixture fixture;
    field_actions::cancel_buff(0);
    TypedField::get().active_ = false;
    field_actions::cancel_buff(1001003);
    field_actions::cancel_buff(-2022179);
    CHECK(sent.empty());
}

TEST_CASE("A cash effect item toggles the owner's effect on and off")
{
    Fixture fixture;
    CHECK(field_actions::effect_item(PINK_HEART));
    CHECK(field_actions::effect_item(5019999));
    field_actions::toggle_item_effect(PINK_HEART);
    auto cmd = only();
    CHECK(cmd.which_body == kitty_game_v1_ClientEnvelope_set_item_effect_tag);
    CHECK(cmd.body.set_item_effect.item_id == PINK_HEART);

    // Another effect replaces the shown one; the shown one clears.
    stand_in<Player>().itemeffect_id = PINK_HEART;
    sent.clear();
    field_actions::toggle_item_effect(5010001);
    CHECK(only().body.set_item_effect.item_id == 5010001);
    sent.clear();
    field_actions::toggle_item_effect(PINK_HEART);
    cmd = only();
    CHECK(cmd.which_body == kitty_game_v1_ClientEnvelope_set_item_effect_tag);
    CHECK(cmd.body.set_item_effect.item_id == 0);
}

TEST_CASE("Other items and an inactive field send no item effect")
{
    Fixture fixture;
    for (const int32_t item : {5000000, 5020000, 5000999, 2000000, 0, -5010000})
    {
        CAPTURE(item);
        CHECK_FALSE(field_actions::effect_item(item));
        field_actions::toggle_item_effect(item);
    }
    TypedField::get().active_ = false;
    field_actions::toggle_item_effect(PINK_HEART);
    TypedField::get().set_item_effect(PINK_HEART);
    TypedField::get().active_ = true;
    TypedField::get().set_item_effect(-1);
    CHECK(sent.empty());
}

TEST_CASE("Recovered HP shows over another actor, never the owner or an absent actor")
{
    Fixture fixture;
    auto& field = TypedField::get();
    for (const int32_t id : {OTHER, OWNER, ABSENT})
    {
        auto e = effect(id, kitty_game_v1_ActorEffect_hp_recovered_tag);
        e.effect.hp_recovered.amount = 25;
        CHECK(field.field_action_effect(e));
    }
    REQUIRE(shown.size() == 1);
    CHECK(shown[0] == std::make_tuple(OTHER, std::string("heal"), 25));
}

TEST_CASE("A catch shows the catch effect on the catching actor, the owner included")
{
    Fixture fixture;
    auto& field = TypedField::get();
    for (const int32_t id : {OTHER, OWNER})
    {
        auto e = effect(id, kitty_game_v1_ActorEffect_monster_caught_tag);
        e.effect.monster_caught = {30, 2270009};
        CHECK(field.field_action_effect(e));
    }
    REQUIRE(shown.size() == 2);
    CHECK(shown[0] == std::make_tuple(OTHER, std::string("effect"), static_cast<int32_t>(CharEffect::CATCH_SUCCESS)));
    CHECK(shown[1] == std::make_tuple(OWNER, std::string("effect"), static_cast<int32_t>(CharEffect::CATCH_SUCCESS)));
}

TEST_CASE("Item effects show and clear on any present actor")
{
    Fixture fixture;
    auto& field = TypedField::get();
    const std::pair<int32_t, int32_t> changes[] = {{OWNER, PINK_HEART}, {OTHER, PINK_HEART}, {OTHER, 0}, {ABSENT, 1}};
    for (const auto& [id, item] : changes)
    {
        auto e = effect(id, kitty_game_v1_ActorEffect_item_effect_tag);
        e.effect.item_effect.item_id = item;
        CHECK(field.field_action_effect(e));
    }
    REQUIRE(shown.size() == 3);
    CHECK(shown[0] == std::make_tuple(OWNER, std::string("item_effect"), PINK_HEART));
    CHECK(shown[1] == std::make_tuple(OTHER, std::string("item_effect"), PINK_HEART));
    CHECK(shown[2] == std::make_tuple(OTHER, std::string("item_effect"), 0));
}

TEST_CASE("Other actor effects are left to their presenters")
{
    Fixture fixture;
    for (const int which : {kitty_game_v1_ActorEffect_skill_cast_tag, kitty_game_v1_ActorEffect_ailments_tag,
             kitty_game_v1_ActorEffect_combo_skill_tag, kitty_game_v1_ActorEffect_mount_tag, 0})
        CHECK_FALSE(TypedField::get().field_action_effect(effect(OTHER, static_cast<pb_size_t>(which))));
    CHECK(shown.empty());
}

TEST_CASE("The Aran combo shows its count and hides once the combo window passes")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(800, 600, 1);
    Constants::set_usable_ui(0, 0, 800, 600, false, false);
    ComboCounter combo;
    CHECK_FALSE(combo.active());
    combo.set(12);
    CHECK(combo.active());
    CHECK(combo.text() == "12 Combo");
    for (int32_t elapsed = Constants::TIMESTEP; elapsed < ComboCounter::SHOW_MS; elapsed += Constants::TIMESTEP)
        combo.update();
    CHECK(combo.active());
    // A new count restarts the window.
    combo.set(13);
    for (int32_t elapsed = Constants::TIMESTEP; elapsed < ComboCounter::SHOW_MS; elapsed += Constants::TIMESTEP)
        combo.update();
    CHECK(combo.active());
    CHECK(combo.text() == "13 Combo");
    combo.update();
    CHECK_FALSE(combo.active());

    // Drawn centred under the given top, with nothing drawn once hidden.
    combo.set(30000);
    const auto pill = combo.bounds(40);
    CHECK(pill.t() > 40);
    CHECK(pill.get_horizontal().center() == Constants::usable_ui().get_horizontal().center());
    test_support::drawn_text.clear();
    combo.draw(40);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "30000 Combo") > 0);
    combo.set(0);
    test_support::drawn_text.clear();
    combo.draw(40);
    CHECK(test_support::drawn_text.empty());
}

TEST_CASE("A zero or negative combo hides the counter")
{
    test_support::HudFixture hud;
    ComboCounter combo;
    combo.set(5);
    combo.set(0);
    CHECK_FALSE(combo.active());
    combo.set(-1);
    CHECK_FALSE(combo.active());
    CHECK(combo.text().empty());
}
