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

// Tests mark the typed field active and read the pending seat command.
#define private public
#include "client/Net/TypedField.h"
#undef private
#include "client/Gameplay/Stage.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/Seating.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t OWNER = 7, OTHER = 8, GONE = 9, CHAIR = 3010000;

    std::vector<ClientEnvelope> commands;
    std::vector<std::pair<Text::Color, std::string>> statuses;
    // Chair changes as (character, item); get_character records the character it returned.
    std::vector<std::pair<int32_t, int32_t>> chairs;
    int32_t looked_up = 0;
    uint64_t next_sequence = 0;
    bool send_ok = true;
}

// The seat seam's real builders and results run against a doubled socket, status line and stage.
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
    }

    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }

    Stage& Stage::get()
    {
        alignas(Stage) static unsigned char storage[sizeof(Stage)];
        return *reinterpret_cast<Stage*>(storage);
    }

    // Departed characters have no object; the chair double only records which one it was given.
    Optional<Char> Stage::get_character(int32_t cid)
    {
        alignas(Char) static unsigned char storage[sizeof(Char)];
        looked_up = cid;
        return cid == GONE ? Optional<Char>() : Optional<Char>(reinterpret_cast<Char*>(storage));
    }

    void Char::set_chair(int32_t item_id) { chairs.emplace_back(looked_up, item_id); }
}

namespace
{
    struct Fixture
    {
        Fixture()
        {
            commands.clear();
            statuses.clear();
            chairs.clear();
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.seat_ = 0;
            field.standing_ = false;
        }
    };

    kitty_game_v1_FieldActor actor(int32_t cid)
    {
        kitty_game_v1_FieldActor a{};
        a.has_character = true;
        a.character.character_id = cid;
        return a;
    }

    kitty_game_v1_FieldActor on_chair(int32_t cid, int32_t item_id)
    {
        auto a = actor(cid);
        a.has_seat = true;
        a.seat.which_seat = kitty_game_v1_ActorSeat_chair_item_id_tag;
        a.seat.seat.chair_item_id = item_id;
        return a;
    }

    kitty_game_v1_FieldActor on_map_seat(int32_t cid, uint32_t seat_id)
    {
        auto a = actor(cid);
        a.has_seat = true;
        a.seat.which_seat = kitty_game_v1_ActorSeat_map_seat_id_tag;
        a.seat.seat.map_seat_id = seat_id;
        return a;
    }

    bool sent_chair(const ClientEnvelope& cmd, int32_t item_id)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_sit_tag &&
               cmd.body.sit.which_seat == kitty_game_v1_Sit_chair_item_id_tag && cmd.body.sit.seat.chair_item_id == item_id;
    }

    const std::pair<Text::Color, std::string> REFUSAL{Text::RED, seating::REFUSED};
}

TEST_CASE("Portable chairs are the typed server's chair item range only")
{
    for (int32_t id : {3010000, 3010001, 3010999, 3011000})
        CHECK(seating::usable_chair(id));
    for (int32_t id : {0, -3010000, 2000000, 3009999, 3011001, 3012005, 3012010, 4000000})
        CHECK_FALSE(seating::usable_chair(id));
}

TEST_CASE("An actor's chair is its portable chair item and zero for a map seat or standing")
{
    CHECK(seating::chair_of(on_chair(OTHER, CHAIR)) == CHAIR);
    CHECK(seating::chair_of(on_chair(OTHER, 3011000)) == 3011000);
    CHECK(seating::chair_of(on_map_seat(OTHER, 0)) == 0);
    CHECK(seating::chair_of(on_map_seat(OTHER, 12)) == 0);
    CHECK(seating::chair_of(actor(OTHER)) == 0);
    auto empty = actor(OTHER);
    empty.has_seat = true; // A seat message with no oneof set is not a chair.
    CHECK(seating::chair_of(empty) == 0);
}

TEST_CASE("Sit, chair and stand send their typed commands")
{
    Fixture fixture;
    auto& field = TypedField::get();

    seating::sit();
    REQUIRE(commands.size() == 1);
    CHECK(commands[0].which_body == kitty_game_v1_ClientEnvelope_sit_tag);
    CHECK(commands[0].body.sit.which_seat == kitty_game_v1_Sit_nearest_seat_tag);
    CHECK(field.seat_ == 1);
    CHECK_FALSE(field.standing_);
    field.seat_result(1, true);

    seating::chair(CHAIR);
    REQUIRE(commands.size() == 2);
    CHECK(sent_chair(commands[1], CHAIR));
    CHECK(field.seat_ == 2);
    field.seat_result(2, true);

    seating::stand();
    REQUIRE(commands.size() == 3);
    CHECK(commands[2].which_body == kitty_game_v1_ClientEnvelope_stand_tag);
    CHECK(field.seat_ == 3);
    CHECK(field.standing_);
    field.seat_result(3, true);
    CHECK(field.seat_ == 0);
    CHECK(statuses.empty());
}

TEST_CASE("Chairs outside the server's range send nothing and leave no command pending")
{
    Fixture fixture;
    for (int32_t id : {0, -1, 3009999, 3011001, 3012005, 2000000})
        seating::chair(id);
    CHECK(commands.empty());
    CHECK(TypedField::get().seat_ == 0);
    seating::chair(3011000);
    REQUIRE(commands.size() == 1);
    CHECK(sent_chair(commands[0], 3011000));
}

TEST_CASE("An inactive field sends no seat command")
{
    Fixture fixture;
    TypedField::get().active_ = false;
    seating::sit();
    seating::chair(CHAIR);
    seating::stand();
    CHECK(commands.empty());
    CHECK(TypedField::get().seat_ == 0);
}

TEST_CASE("One seat command is pending at a time and the answer allows the next")
{
    Fixture fixture;
    auto& field = TypedField::get();
    seating::chair(CHAIR);
    seating::sit();
    seating::stand();
    seating::chair(CHAIR + 1);
    CHECK(commands.size() == 1);

    field.seat_result(2, true); // Another request's answer leaves this one pending.
    field.seat_result(0, false);
    CHECK(field.seat_ == 1);
    seating::stand();
    CHECK(commands.size() == 1);
    CHECK(statuses.empty());

    field.seat_result(1, true);
    seating::stand();
    CHECK(commands.size() == 2);
    field.seat_result(1, false); // A repeated answer is ignored.
    CHECK(field.seat_ == 2);
    CHECK(statuses.empty());
}

TEST_CASE("An unsent seat command stays retryable")
{
    Fixture fixture;
    send_ok = false;
    seating::chair(CHAIR);
    CHECK(TypedField::get().seat_ == 0);
    send_ok = true;
    seating::chair(CHAIR);
    CHECK(commands.size() == 2);
    CHECK(TypedField::get().seat_ == 1);
}

TEST_CASE("A refused sit shows a red status line for chairs and map seats")
{
    Fixture fixture;
    auto& field = TypedField::get();
    seating::chair(CHAIR);
    field.seat_result(1, false);
    REQUIRE(statuses.size() == 1);
    CHECK(statuses[0] == REFUSAL);
    CHECK(field.seat_ == 0);

    seating::sit();
    field.seat_result(2, false);
    REQUIRE(statuses.size() == 2);
    CHECK(statuses[1] == REFUSAL);

    seating::chair(CHAIR); // The refusal does not block the next attempt.
    field.seat_result(3, true);
    CHECK(statuses.size() == 2);
}

TEST_CASE("A refused stand shows nothing and allows the next command")
{
    Fixture fixture;
    auto& field = TypedField::get();
    seating::stand();
    field.seat_result(1, false);
    CHECK(statuses.empty());
    CHECK(field.seat_ == 0);
    seating::sit();
    CHECK(commands.size() == 2);
    CHECK_FALSE(field.standing_);
}

TEST_CASE("Actor seats show and clear the portable chair on that character")
{
    Fixture fixture;
    auto& field = TypedField::get();
    field.seat(on_chair(OTHER, CHAIR));
    field.seat(on_chair(OWNER, 3010001));
    field.seat(on_map_seat(OTHER, 0));
    field.seat(actor(OWNER));
    field.seat(on_chair(GONE, CHAIR)); // A departed character has nothing to show.
    const std::vector<std::pair<int32_t, int32_t>> expected{{OTHER, CHAIR}, {OWNER, 3010001}, {OTHER, 0}, {OWNER, 0}};
    CHECK(chairs == expected);
    CHECK(commands.empty());
}
