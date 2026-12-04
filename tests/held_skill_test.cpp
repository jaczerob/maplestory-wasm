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

// Tests mark the typed field active and read the open hold and pending teleport.
#define private public
#include "client/Net/TypedField.h"
#undef private
#include "client/Gameplay/Stage.h"
#include "client/Net/HeldSkills.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t BIG_BANG = 2121001, GRENADE = 5201002, HURRICANE = 3121004, TELEPORT = 2101002;

    std::vector<ClientEnvelope> commands;
    // Combat presentations as (skill, target x); releases record x = 0.
    std::vector<std::pair<int32_t, int16_t>> releases, teleports;
    uint64_t next_sequence = 0;
    bool send_ok = true;
}

// The held skill seam's real builders and results run against a doubled socket, stage and combat.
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

    Combat& Stage::get_combat()
    {
        alignas(Combat) static unsigned char storage[sizeof(Combat)];
        return *reinterpret_cast<Combat*>(storage);
    }

    void Combat::show_release(int32_t skill_id) { releases.emplace_back(skill_id, 0); }
    void Combat::teleported(int32_t skill_id, Point<int16_t> target) { teleports.emplace_back(skill_id, target.x()); }
}

namespace
{
    struct Fixture
    {
        Fixture()
        {
            commands.clear();
            releases.clear();
            teleports.clear();
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.portal_ = field.attack_ = field.melee_ = field.teleport_ = 0;
            field.hold_ = {};
            field.endpoint_ = {40, -11};
        }
    };

    kitty_game_v1_HeldSkillResult result(bool accepted, uint64_t nonce = 0)
    {
        kitty_game_v1_HeldSkillResult value{};
        value.accepted = accepted;
        value.nonce = nonce;
        return value;
    }

    bool sent_begin(const ClientEnvelope& cmd, int32_t skill)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_begin_held_skill_tag && cmd.body.begin_held_skill.skill_id == skill;
    }

    bool sent_release(const ClientEnvelope& cmd, int32_t skill, uint64_t nonce)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_release_held_skill_tag &&
               cmd.body.release_held_skill.skill_id == skill && cmd.body.release_held_skill.nonce == nonce;
    }

    bool sent_pulse(const ClientEnvelope& cmd, int32_t skill, uint64_t nonce)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_begin_attack_tag && cmd.body.begin_attack.skill_id == skill &&
               cmd.body.begin_attack.held_nonce == nonce;
    }

    // Opens skill's hold with the server's nonce; the begin is the last command.
    void open(int32_t skill, uint64_t nonce)
    {
        auto& field = TypedField::get();
        CHECK_FALSE(field.hold(skill));
        REQUIRE(sent_begin(commands.back(), skill));
        field.held_result(next_sequence, result(true, nonce));
    }
}

TEST_CASE("Held skills are the v83 charges and continuous attacks")
{
    for (int32_t id : {2121001, 2221001, 2321001, 5201002, 14111006, 5101004, 15101003, 3121004, 13111002, 5221004})
        CHECK(held_skills::held(id));
    for (int32_t id : {3121004, 13111002, 5221004})
        CHECK(held_skills::continuous(id));
    for (int32_t id : {2121001, 5201002, 14111006, 5101004, 15101003})
        CHECK_FALSE(held_skills::continuous(id));
    for (int32_t id : {0, 2001004, 2101002, 3121003, 5101003, 15101002, -2121001})
        CHECK_FALSE(held_skills::held(id));
}

TEST_CASE("A charge opens on press and fires on release with the server's nonce")
{
    Fixture fixture;
    auto& field = TypedField::get();
    CHECK_FALSE(field.hold(BIG_BANG));
    REQUIRE(commands.size() == 1);
    CHECK(sent_begin(commands[0], BIG_BANG));
    CHECK_FALSE(field.hold(BIG_BANG)); // Key repeat.
    CHECK_FALSE(field.hold(GRENADE));  // One hold at a time.
    CHECK(commands.size() == 1);

    field.release_hold(BIG_BANG); // Released before the nonce arrived.
    CHECK(commands.size() == 1);
    field.held_result(1, result(true, 4));
    REQUIRE(commands.size() == 2);
    CHECK(sent_release(commands[1], BIG_BANG, 4));
    field.release_hold(BIG_BANG);
    CHECK(commands.size() == 2);

    kitty_game_v1_HeldSkillResult fired = result(true);
    fired.charge_ms = 640;
    field.held_result(2, fired);
    REQUIRE(releases.size() == 1);
    CHECK(releases[0].first == BIG_BANG);
    CHECK(field.hold_.skill == 0);

    open(GRENADE, 5);
    field.release_hold(GRENADE);
    REQUIRE(sent_release(commands.back(), GRENADE, 5));
    field.held_result(next_sequence, result(true));
    CHECK(releases.size() == 2);
}

TEST_CASE("A Corkscrew Blow charge opens and releases like the other charges")
{
    constexpr int32_t CORKSCREW = 5101004;
    Fixture fixture;
    auto& field = TypedField::get();
    open(CORKSCREW, 6);
    CHECK(field.pulse_due() == 0); // A charge never pulses.
    field.release_hold(CORKSCREW);
    REQUIRE(sent_release(commands.back(), CORKSCREW, 6));
    kitty_game_v1_HeldSkillResult fired = result(true);
    fired.charge_ms = 300;
    field.held_result(next_sequence, fired);
    REQUIRE(releases.size() == 1);
    CHECK(releases[0].first == CORKSCREW);

    open(CORKSCREW, 7);
    field.release_hold(CORKSCREW);
    field.held_result(next_sequence, result(false)); // A refused release shows no pose.
    CHECK(releases.size() == 1);
    CHECK(field.hold_.skill == 0);
}

TEST_CASE("Refused, nonce-less, failed and errored holds close without a pose")
{
    Fixture fixture;
    auto& field = TypedField::get();
    open(BIG_BANG, 0); // Accepted without a nonce cannot be released.
    CHECK(field.hold_.skill == 0);
    CHECK_FALSE(field.hold(BIG_BANG));
    field.held_result(next_sequence, result(false, 7)); // Refused begin.
    CHECK(field.hold_.skill == 0);

    open(BIG_BANG, 4);
    field.held_result(99, result(true)); // Not this hold's reply.
    CHECK(field.hold_.nonce == 4);
    field.release_hold(BIG_BANG);
    field.held_result(next_sequence, result(false)); // Refused release.
    CHECK(field.hold_.skill == 0);

    open(BIG_BANG, 6);
    field.release_hold(BIG_BANG);
    field.held_result(next_sequence, {}); // A ProtocolError reply.
    CHECK(field.hold_.skill == 0);

    open(BIG_BANG, 8);
    send_ok = false;
    field.release_hold(BIG_BANG);
    CHECK(field.hold_.skill == 0);
    CHECK_FALSE(field.hold(BIG_BANG));
    CHECK(field.hold_.skill == 0);
    CHECK(releases.empty());
}

TEST_CASE("A continuous hold pulses with its nonce at the pulse spacing until released")
{
    Fixture fixture;
    auto& field = TypedField::get();
    CHECK(field.pulse_due() == 0);
    open(HURRICANE, 9);
    REQUIRE(field.pulse_due() == HURRICANE);
    CHECK(field.hold(HURRICANE));
    REQUIRE(sent_pulse(commands.back(), HURRICANE, 9));
    const auto pulses = commands.size();

    for (int tick = 0; tick < held_skills::PULSE_TICKS + 2; ++tick) CHECK(field.pulse_due() == 0); // The pulse is pending.
    field.attack_ = 0;
    CHECK(field.pulse_due() == HURRICANE); // The spacing ran while the pulse was pending.
    CHECK(field.hold(HURRICANE));
    CHECK(commands.size() == pulses + 1);
    field.attack_ = 0;
    CHECK_FALSE(field.hold(HURRICANE)); // Key repeat inside the spacing.
    for (int tick = 1; tick < held_skills::PULSE_TICKS; ++tick) CHECK(field.pulse_due() == 0);
    CHECK(field.pulse_due() == HURRICANE);
    CHECK(commands.size() == pulses + 1);

    field.attack_ = 0;
    field.release_hold(HURRICANE);
    REQUIRE(sent_release(commands.back(), HURRICANE, 9));
    CHECK(field.pulse_due() == 0);
    field.held_result(next_sequence, result(true));
    CHECK(releases.empty()); // Pulses already showed their poses.
    CHECK(field.hold_.skill == 0);
}

TEST_CASE("Charges and pending attacks never pulse")
{
    Fixture fixture;
    auto& field = TypedField::get();
    open(BIG_BANG, 3);
    CHECK(field.pulse_due() == 0);
    CHECK_FALSE(field.hold(BIG_BANG));
    field.hold_ = {};
    open(HURRICANE, 4);
    field.attack_ = 77;
    CHECK(field.pulse_due() == 0);
    CHECK_FALSE(field.hold(HURRICANE));
    CHECK(sent_begin(commands.back(), HURRICANE));
}

TEST_CASE("An inactive or portaling field opens no hold and sends no teleport")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.active_ = false;
    CHECK_FALSE(field.hold(BIG_BANG));
    field.teleport(TELEPORT, 1, 0);
    field.active_ = true;
    field.portal_ = 5;
    CHECK_FALSE(field.hold(BIG_BANG));
    field.teleport(TELEPORT, 1, 0);
    CHECK(commands.empty());
    CHECK(field.hold_.skill == 0);
    CHECK(field.teleport_ == 0);
}

TEST_CASE("A teleport sends its direction and its reset presents the arrival")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.teleport(TELEPORT, -1, 0);
    REQUIRE(commands.size() == 1);
    const auto& use = commands[0].body.use_skill;
    CHECK(commands[0].which_body == kitty_game_v1_ClientEnvelope_use_skill_tag);
    CHECK(use.skill_id == TELEPORT);
    CHECK(use.has_teleport);
    CHECK(use.teleport.horizontal == -1);
    CHECK(use.teleport.vertical == 0);
    field.teleport(TELEPORT, 1, 0); // One at a time.
    CHECK(commands.size() == 1);

    CHECK_FALSE(field.teleported(0));
    CHECK_FALSE(field.teleported(2));
    CHECK(field.teleported(1));
    REQUIRE(teleports.size() == 1);
    CHECK(teleports[0] == std::make_pair(TELEPORT, int16_t{40}));
    field.teleport_result(2);
    CHECK(field.teleport_ == 1);
    field.teleport_result(1);
    CHECK(field.teleport_ == 0);

    field.teleport(TELEPORT, 0, 1); // A refusal clears it without moving.
    REQUIRE(commands.size() == 2);
    CHECK(commands[1].body.use_skill.teleport.vertical == 1);
    field.teleport_result(2);
    CHECK(field.teleport_ == 0);
    CHECK(teleports.size() == 1);

    send_ok = false;
    field.teleport(TELEPORT, 1, 0);
    CHECK(field.teleport_ == 0);
}
