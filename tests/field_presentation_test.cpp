#include <doctest/doctest.h>

#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"

// Tests set the typed field's owner, the stand-ins' shown item effect and the UI state.
#define private public
#include "client/Character/Player.h"
#include "client/IO/UI.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/FieldPresentation.h"
#include "client/Net/Messaging.h"
#include "client/Net/MonsterBook.h"

using namespace jrc;
using game::TypedField;

namespace
{
    constexpr int32_t OWNER = 7, OTHER = 8, ABSENT = 9, SWORD = 1302000;

    // Presenter calls as (actor or mob, what, value).
    std::vector<std::tuple<int32_t, std::string, int32_t>> shown;
    std::map<int32_t, std::pair<std::string, int32_t>> guilds; // actor -> (name, emblem logo)
    std::vector<std::string> statuses;
    std::vector<std::pair<std::string, std::string>> chat_lines; // (line, tooltip)
    bool statusbar_present = true;
    Questlog quests;

    template <typename T>
    T& stand_in()
    {
        alignas(T) static unsigned char storage[sizeof(T)];
        return *reinterpret_cast<T*>(storage);
    }

    alignas(Char) unsigned char other_storage[sizeof(Char)];
    Char* other() { return reinterpret_cast<Char*>(other_storage); }
    Char* actor(int32_t id) { return id == OWNER ? &stand_in<Player>() : id == OTHER ? other() : nullptr; }
    int32_t id_of(const Char* c) { return c == other() ? OTHER : OWNER; }

    // The status bar is an inert stand-in whose lines the test records.
    class TestState : public UIStateNull
    {
        UIElement* get(UIElement::Type type) override
        {
            return type == UIElement::STATUSBAR && statusbar_present ? &stand_in<UIStatusbar>() : nullptr;
        }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            shown.clear();
            guilds.clear();
            statuses.clear();
            chat_lines.clear();
            statusbar_present = true;
            quests = Questlog{};
            UI::get().state = std::make_unique<TestState>();
            field().owner_ = OWNER;
            stand_in<Player>().itemeffect_id = 0;
            other()->itemeffect_id = 0;
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }

        static TypedField& field() { return TypedField::get(); }
    };

    kitty_game_v1_FieldActor field_actor(int32_t id, const char* guild, int32_t logo, int32_t item_effect)
    {
        kitty_game_v1_FieldActor a{};
        a.character.character_id = id;
        a.has_guild = guild != nullptr;
        a.guild.name = const_cast<char*>(guild);
        a.guild.has_emblem = true;
        a.guild.emblem.logo = logo;
        a.item_effect_id = item_effect;
        return a;
    }

    kitty_game_v1_ActorEffect card(int32_t actor_id, int32_t card_id, bool full)
    {
        kitty_game_v1_ActorEffect e{};
        e.actor_id = actor_id;
        e.which_effect = kitty_game_v1_ActorEffect_monster_card_gained_tag;
        e.effect.monster_card_gained = {card_id, full};
        return e;
    }

    using Shown = std::tuple<int32_t, std::string, int32_t>;
}

// The glue runs against a doubled stage, characters, mobs, status bar and item names.
namespace jrc
{
    namespace game
    {
        TypedField& TypedField::get()
        {
            static TypedField field;
            return field;
        }
    }

    Stage& Stage::get() { return stand_in<Stage>(); }
    Player& Stage::get_player() { return stand_in<Player>(); }
    Optional<Char> Stage::get_character(int32_t cid) { return actor(cid); }
    MapMobs& Stage::get_mobs() { return stand_in<MapMobs>(); }
    void Stage::show_character_effect(int32_t cid, CharEffect::Id effect) { shown.emplace_back(cid, "effect", effect); }
    Questlog& Player::get_quests() { return quests; }

    void Char::set_guild(const std::string& name, const kitty_game_v1_GuildEmblem& emblem)
    {
        guilds[id_of(this)] = {name, emblem.logo};
    }
    const std::string& Char::get_guild() const { return guilds[id_of(this)].first; }
    void Char::set_item_effect(int32_t item_id) { shown.emplace_back(id_of(this), "item_effect", item_id); }
    void Char::show_item_buff(int32_t item_id) { shown.emplace_back(id_of(this), "item_buff", item_id); }
    void MapMobs::show_summon_hit(int32_t oid, int32_t skill_id) { shown.emplace_back(oid, "summon_hit", skill_id); }

    void messaging::show_status(Text::Color, const std::string& message) { statuses.push_back(message); }
    std::string monster_book::card_name(int32_t card_id) { return "Card " + std::to_string(card_id); }
    const std::string& ItemData::get_name() const
    {
        static const std::string sword = "Sword", unknown;
        return itemid == SWORD ? sword : unknown;
    }
    void UIStatusbar::send_chatline(const std::string& line, UIChatbar::LineType) { chat_lines.emplace_back(line, ""); }
    void UIStatusbar::send_tooltip_line(const std::string& line, UIChatbar::LineType, const std::string& tooltip)
    {
        chat_lines.emplace_back(line, tooltip);
    }
}

TEST_CASE("Whisper lines name the sender's channel only when another channel sent them")
{
    using presentation::whisper_line;
    CHECK(whisper_line("Remote", "", 2, "hi") == "[From Remote (Ch. 2)] hi");
    CHECK(whisper_line("Friend", "", 0, "hi") == "[From Friend] hi");
    CHECK(whisper_line("Friend", "", -1, "hi") == "[From Friend] hi");
    CHECK(whisper_line("Player", "Remote", 2, "hi") == "[To Remote] hi"); // An echo never carries a channel.
}

TEST_CASE("Find, Gachapon and full-card lines")
{
    CHECK(presentation::find_line("Friend", "Henesys", -120, 34) == "Friend is at Henesys (-120, 34).");
    CHECK(presentation::find_line("Friend", "Henesys", 0, 0) == "Friend is at Henesys (0, 0).");
    CHECK(presentation::gachapon_line("Player", "Henesys", "Sword") == "Player : got a(n) Sword from the Henesys Gachapon!");
    CHECK(presentation::card_full_line("Snail Card") == "Monster Book: Snail Card is already at its maximum level.");
}

TEST_CASE("Equipment tooltips list nonzero stats with signs, then the upgrade slots")
{
    kitty_game_v1_EquipmentAttributes stats{};
    CHECK(presentation::equipment_tooltip(stats) == "Number of Upgrades Available: 0");
    stats.upgrade_slots = 7;
    stats.strength = 12;
    stats.weapon_attack = 17;
    stats.speed = -2;
    stats.level = 5; // Not a stat line.
    CHECK(presentation::equipment_tooltip(stats) ==
        "STR: +12\nWeapon Attack: +17\nSpeed: -2\nNumber of Upgrades Available: 7");
}

TEST_CASE("Actor tags show the guild and change the item effect only when it differs")
{
    Fixture fixture;
    auto& field = Fixture::field();
    field.show_actor_tags(field_actor(OTHER, "Kitties", 3004, 5010000));
    CHECK(guilds[OTHER] == std::make_pair(std::string("Kitties"), 3004));
    CHECK(shown == std::vector<Shown>{{OTHER, "item_effect", 5010000}});

    other()->itemeffect_id = 5010000;
    shown.clear();
    field.show_actor_tags(field_actor(OTHER, nullptr, 0, 5010000));
    CHECK(guilds[OTHER].first.empty()); // No guild hides the tag.
    CHECK(shown.empty());               // The same effect keeps its animation.

    field.show_actor_tags(field_actor(OTHER, nullptr, 0, 0));
    CHECK(shown == std::vector<Shown>{{OTHER, "item_effect", 0}});

    shown.clear();
    field.show_actor_tags(field_actor(ABSENT, "Kitties", 1, 5010000));
    CHECK(shown.empty());
    CHECK(guilds.count(ABSENT) == 0);
}

TEST_CASE("A guild emblem change keeps the tag's name, and untagged or absent actors ignore it")
{
    Fixture fixture;
    auto& field = Fixture::field();
    field.show_actor_tags(field_actor(OTHER, "Kitties", 3004, 0));
    kitty_game_v1_GuildEmblemShown changed{};
    changed.character_id = OTHER;
    changed.emblem.logo = 3005;
    field.guild_emblem(changed);
    CHECK(guilds[OTHER] == std::make_pair(std::string("Kitties"), 3005));

    changed.character_id = OWNER;
    field.guild_emblem(changed);
    CHECK(guilds[OWNER].first.empty());
    CHECK(guilds[OWNER].second == 0);
    changed.character_id = ABSENT;
    field.guild_emblem(changed);
    CHECK(guilds.count(ABSENT) == 0);
}

TEST_CASE("Monster cards play for others, and the owner hears only of a full card")
{
    Fixture fixture;
    auto& field = Fixture::field();
    CHECK(field.presentation_effect(card(OTHER, 0, false)));
    CHECK(shown == std::vector<Shown>{{OTHER, "effect", CharEffect::MONSTER_CARD}});

    shown.clear();
    CHECK(field.presentation_effect(card(OWNER, 2380001, false)));
    CHECK(shown.empty());
    CHECK(statuses.empty());

    CHECK(field.presentation_effect(card(OWNER, 2380001, true)));
    CHECK(shown.empty());
    CHECK(statuses == std::vector<std::string>{"Monster Book: Card 2380001 is already at its maximum level."});
}

TEST_CASE("Script item buffs play for every present actor, and other effects are not presentation effects")
{
    Fixture fixture;
    auto& field = Fixture::field();
    kitty_game_v1_ActorEffect buff{};
    buff.which_effect = kitty_game_v1_ActorEffect_item_buff_tag;
    buff.effect.item_buff.item_id = 2022109;
    for (const int32_t id : {OWNER, OTHER, ABSENT})
    {
        buff.actor_id = id;
        CHECK(field.presentation_effect(buff));
    }
    CHECK(shown == std::vector<Shown>{{OWNER, "item_buff", 2022109}, {OTHER, "item_buff", 2022109}});

    kitty_game_v1_ActorEffect other_effect{};
    other_effect.which_effect = kitty_game_v1_ActorEffect_item_effect_tag;
    CHECK_FALSE(field.presentation_effect(other_effect));
}

TEST_CASE("Summon attacks show the hit art on each target, and other actions show none")
{
    Fixture fixture;
    auto& field = Fixture::field();
    int32_t targets[] = {30, 31};
    kitty_game_v1_SummonChanged change{};
    change.has_state = true;
    change.state.skill_id = 3111005;
    change.action = kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK;
    change.target_mob_object_ids = targets;
    change.target_mob_object_ids_count = 2;
    field.summon_hits(change);
    CHECK(shown == std::vector<Shown>{{30, "summon_hit", 3111005}, {31, "summon_hit", 3111005}});

    shown.clear();
    change.action = kitty_game_v1_SummonAction_SUMMON_ACTION_HIT;
    field.summon_hits(change);
    change.action = kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK;
    change.target_mob_object_ids_count = 0;
    field.summon_hits(change);
    CHECK(shown.empty());
}

TEST_CASE("Area records are replaced by the snapshot and updated one at a time")
{
    Fixture fixture;
    auto& field = Fixture::field();
    quests.set_area_info(5, "stale");
    kitty_game_v1_AreaInfoRecord records[] = {{7, nullptr}, {21002, const_cast<char*>("1")}};
    kitty_game_v1_OwnerAreaInfo owner{};
    owner.records = records;
    owner.records_count = 2;
    field.area_info(owner);
    CHECK(quests.get_area_info() == std::map<int32_t, std::string>{{7, ""}, {21002, "1"}});

    kitty_game_v1_AreaInfoChanged changed{};
    changed.has_record = true;
    changed.record = {21002, const_cast<char*>("2")};
    field.area_info_changed(changed);
    CHECK(quests.get_area_info().at(21002) == "2");
    changed.has_record = false;
    changed.record = {9, const_cast<char*>("x")};
    field.area_info_changed(changed);
    CHECK(quests.get_area_info().count(9) == 0);

    field.area_info(kitty_game_v1_OwnerAreaInfo{}); // An absent view clears them.
    CHECK(quests.get_area_info().empty());
}

TEST_CASE("Gachapon prizes print a megaphone line, and equipment adds its stats as the tooltip")
{
    Fixture fixture;
    auto& field = Fixture::field();
    kitty_game_v1_GachaponNotice notice{};
    notice.winner_name = const_cast<char*>("Player");
    notice.town = const_cast<char*>("Henesys");
    notice.item_id = SWORD;
    notice.quantity = 1;
    notice.has_equipment = true;
    notice.equipment.strength = 12;
    notice.equipment.upgrade_slots = 7;
    field.gachapon(notice);
    notice.has_equipment = false;
    field.gachapon(notice);
    CHECK(chat_lines == std::vector<std::pair<std::string, std::string>>{
        {"Player : got a(n) Sword from the Henesys Gachapon!", "STR: +12\nNumber of Upgrades Available: 7"},
        {"Player : got a(n) Sword from the Henesys Gachapon!", ""}});

    statusbar_present = false;
    field.gachapon(notice);
    CHECK(chat_lines.size() == 2);
}
