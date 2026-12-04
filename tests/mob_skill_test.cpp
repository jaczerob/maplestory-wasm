#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "support/map_fixture.h"

// Tests mark the typed field active and fill its queued reports, buffs and presented ailments.
#define private public
#include "client/Net/TypedField.h"
#undef private
#include "client/Gameplay/Stage.h"
#include "client/Gameplay/MapleMap/MobSkillBook.h"
#include "nlnx/nx.hpp"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t BODY_PRESSURE = 21101003;

    std::vector<ClientEnvelope> commands;
    // Presentations: (mob, skill, level) casts, (mob, amount) heals and (skill, level) owner ailments.
    std::vector<std::tuple<int32_t, int32_t, int32_t>> casts;
    std::vector<std::pair<int32_t, int32_t>> heals, affected;
    uint64_t next_sequence = 0;
    bool send_ok = true;
}

// The mob skill seam's real builders and presenters run against a doubled socket, stage, mobs and combat.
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
            commands.push_back(cmd);
            return send_ok ? ++next_sequence : 0;
        }

        bool TypedField::flush() { return true; }
    }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    MapMobs& Stage::get_mobs()
    {
        alignas(MapMobs) static unsigned char storage[sizeof(MapMobs)];
        return *reinterpret_cast<MapMobs*>(storage);
    }

    Combat& Stage::get_combat()
    {
        alignas(Combat) static unsigned char storage[sizeof(Combat)];
        return *reinterpret_cast<Combat*>(storage);
    }

    void MapMobs::show_skill(int32_t oid, int32_t skill_id, int32_t level) { casts.emplace_back(oid, skill_id, level); }
    void Combat::show_mob_heal(int32_t oid, int32_t amount) { heals.emplace_back(oid, amount); }
    void Combat::show_affected(int32_t mob_skill_id, int32_t level) { affected.emplace_back(mob_skill_id, level); }
}

namespace
{
    struct Fixture
    {
        Fixture()
        {
            commands.clear();
            casts.clear();
            heals.clear();
            affected.clear();
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.portal_ = 0;
            field.owner_ = 7;
            field.mob_reports_.clear();
            field.buff_sources_.clear();
            field.body_pressure_.clear();
            field.ailments_.clear();
        }
    };

    // Mob.wz info/skill shaped like Mano's, plus one entry with no MobSkill.img level.
    test_support::MapNode mob_info()
    {
        return {"info", 0, {{"skill", 0, {
            {"0", 0, {{"skill", 126}, {"level", 7}, {"action", 2}}},
            {"1", 0, {{"skill", 200}, {"level", 78}}},
            {"2", 0, {{"skill", 199}, {"level", 1}, {"action", 1}}},
        }}}};
    }

    test_support::MapNode mob_skill_img()
    {
        return {"", 0, {{"MobSkill.img", 0, {
            {"126", 0, {{"level", 0, {{"7", 0, {{"interval", 15}, {"x", 80}}}}}}},
            {"200", 0, {{"level", 0, {{"78", 0, {{"interval", 10}, {"hp", 90}}}}}}},
        }}}};
    }

    std::vector<mob_skills::Skill> book(std::initializer_list<std::tuple<int32_t, int32_t, int64_t>> rows)
    {
        std::vector<mob_skills::Skill> skills;
        for (const auto& [id, hp, ready] : rows) {
            mob_skills::Skill skill;
            skill.id = id;
            skill.hp = hp;
            skill.ready_at = ready;
            skills.push_back(skill);
        }
        return skills;
    }

    size_t first(size_t) { return 0; }
    size_t last(size_t count) { return count - 1; }

    kitty_game_v1_MobMovementReport queued(int32_t oid)
    {
        kitty_game_v1_MobMovementReport report{};
        report.object_id = oid;
        report.report_sequence = 3;
        return report;
    }

    bool sent_body_pressure(const ClientEnvelope& cmd, int32_t oid)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_report_body_pressure_hit_tag &&
               cmd.body.report_body_pressure_hit.mob_object_id == oid;
    }

    // The repeated field is a pointer (malloc nanopb); each list keeps its rows alive for the test run.
    kitty_game_v1_ActorAilments ailments(std::initializer_list<std::tuple<kitty_game_v1_AilmentKind, int32_t, int32_t>> rows)
    {
        static std::deque<std::vector<kitty_game_v1_PlayerAilment>> storage;
        auto& items = storage.emplace_back();
        for (const auto& [kind, skill, level] : rows) {
            auto& ailment = items.emplace_back();
            ailment.kind = kind;
            ailment.mob_skill_id = skill;
            ailment.mob_skill_level = level;
        }
        return {static_cast<pb_size_t>(items.size()), items.data()};
    }
}

TEST_CASE("The skill book reads the WZ list with each MobSkill.img interval and HP threshold")
{
    test_support::NxFixture skill_nx{mob_skill_img()}, mob_nx{mob_info()};
    nl::nx::skill = skill_nx.root();
    const auto skills = mob_skills::load(mob_nx.root());
    nl::nx::skill = {};
    REQUIRE(skills.size() == 2); // The entry without a MobSkill.img level is skipped.
    CHECK(skills[0].id == 126);
    CHECK(skills[0].level == 7);
    CHECK(skills[0].action == 2);
    CHECK(skills[0].interval_ms == 15000);
    CHECK(skills[0].hp == 100);
    CHECK(skills[1].id == 200);
    CHECK(skills[1].action == 1);
    CHECK(skills[1].interval_ms == 10000);
    CHECK(skills[1].hp == 90);
    CHECK(skills[1].ready_at == 0);

    test_support::NxFixture empty{{"info", 0, {{"level", 3}}}};
    CHECK(mob_skills::load(empty.root()).empty());
}

TEST_CASE("The AI casts a ready skill at or under its HP threshold, picked at random")
{
    CHECK(mob_skills::choose({}, 0, 100, first) == -1);
    const auto skills = book({{126, 100, 5000}, {200, 90, 0}, {112, 100, 0}});
    CHECK(mob_skills::choose(skills, 4999, 100, first) == 2);   // 126 cools down, 200 needs 90% HP.
    CHECK(mob_skills::choose(skills, 5000, 100, first) == 0);   // Ready exactly at its time.
    CHECK(mob_skills::choose(skills, 5000, 100, last) == 2);
    CHECK(mob_skills::choose(skills, 4999, 90, last) == 2);     // 200 at its threshold is a candidate.
    CHECK(mob_skills::choose(skills, 4999, 90, first) == 1);
    CHECK(mob_skills::choose(book({{126, 50, 0}}), 0, 51, first) == -1);
    CHECK(mob_skills::choose(book({{126, 100, 1}}), 0, 1, first) == -1);
}

TEST_CASE("A skill request rides only the mob's queued report")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.mob_reports_ = {queued(4), queued(5)};
    field.request_mob_skill(4, 126, 7);
    field.request_mob_skill(9, 200, 78); // Nothing queued for this mob.
    REQUIRE(field.mob_reports_.size() == 2);
    CHECK(field.mob_reports_[0].has_skill);
    CHECK(field.mob_reports_[0].skill.skill_id == 126);
    CHECK(field.mob_reports_[0].skill.level == 7);
    CHECK_FALSE(field.mob_reports_[1].has_skill);
    CHECK(commands.empty());
}

TEST_CASE("Body Pressure reports touches while the buff is on, once a second per mob")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.body_pressure(4, 10'000);
    CHECK(commands.empty()); // No buff.

    field.buff_sources_ = {BODY_PRESSURE};
    field.body_pressure(4, 10'000);
    REQUIRE(commands.size() == 1);
    CHECK(sent_body_pressure(commands[0], 4));
    field.body_pressure(4, 10'999);
    CHECK(commands.size() == 1);
    field.body_pressure(5, 10'999); // Another mob has its own second.
    field.body_pressure(4, 11'000);
    REQUIRE(commands.size() == 3);
    CHECK(sent_body_pressure(commands[1], 5));
    CHECK(sent_body_pressure(commands[2], 4));

    send_ok = false;
    field.body_pressure(6, 20'000);
    send_ok = true;
    field.body_pressure(6, 20'001); // A failed send is not throttled.
    REQUIRE(commands.size() == 5);
    CHECK(sent_body_pressure(commands[4], 6));

    field.portal_ = 3;
    field.body_pressure(7, 30'000);
    field.portal_ = 0;
    field.active_ = false;
    field.body_pressure(7, 30'000);
    CHECK(commands.size() == 5);
}

TEST_CASE("Body Pressure's per-mob throttle prunes expired mobs")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.buff_sources_ = {BODY_PRESSURE};
    for (int32_t oid = 1; oid <= 64; ++oid)
        field.body_pressure(oid, 1'000);
    field.body_pressure(100, 2'000);
    CHECK(field.body_pressure_.size() == 1);
    CHECK(commands.size() == 65);
}

TEST_CASE("Casts, heals and the owner's new ailments reach their presenters")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.mob_skill_cast({30, 126, 7});
    field.mob_healed({30, 700});
    REQUIRE(casts.size() == 1);
    CHECK(casts[0] == std::make_tuple(30, 126, 7));
    REQUIRE(heals.size() == 1);
    CHECK(heals[0] == std::make_pair(30, 700));

    const auto slow = std::make_tuple(kitty_game_v1_AilmentKind_AILMENT_KIND_SLOW, 126, 7);
    const auto stun = std::make_tuple(kitty_game_v1_AilmentKind_AILMENT_KIND_STUN, 123, 1);
    field.ailments(7, ailments({slow}));
    field.ailments(7, ailments({slow, stun}));
    field.ailments(7, ailments({stun}));
    field.ailments(7, ailments({}));
    field.ailments(7, ailments({slow}));
    field.ailments(8, ailments({stun})); // Another actor.
    REQUIRE(affected.size() == 3);
    CHECK(affected[0] == std::make_pair(126, 7));
    CHECK(affected[1] == std::make_pair(123, 1));
    CHECK(affected[2] == std::make_pair(126, 7));
}

TEST_CASE("Only a Seduce cast names the mob a seduced owner walks toward")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.seducer_ = 0;
    field.mob_skill_cast({30, 126, 7});
    CHECK(field.seducer_ == 0);
    field.mob_skill_cast({31, 128, 1});
    CHECK(field.seducer_ == 31);
    field.mob_skill_cast({32, 129, 1});
    CHECK(field.seducer_ == 31);
}
