#include <doctest/doctest.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

// Tests swap the UI state, read the pending special item command and mark the typed field active.
#define private public
#include "client/IO/UI.h"
#include "client/Net/TypedField.h"
#undef private
#include "client/Character/SkillId.h"
#include "client/Data/ItemData.h"
#include "client/Gameplay/Stage.h"
#include "client/IO/KeyAction.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/Handlers/MessagingHandlers.h"
#include "client/Net/InventoryCommands.h"
#include "client/Net/Mounts.h"
#include "client/Net/SpecialItems.h"

using namespace jrc;
using game::ClientEnvelope;
using game::TypedField;

namespace
{
    constexpr int32_t NET = 2270002, TARGET_MOB = 9300157, MOB_OID = 1000, SCROLL = 2040001, HAT = 1002000,
        POTION = 2000000;
    constexpr Point<int16_t> OWNER_AT{500, 300};
    const Rectangle<int16_t> NET_RANGE{-70, 70, -100, 20};

    using Status = std::pair<Text::Color, std::string>;
    std::vector<ClientEnvelope> commands;
    std::vector<std::pair<int16_t, int32_t>> used, fed;
    std::vector<Status> statuses;
    std::map<std::pair<InventoryType::Id, int16_t>, int32_t> slots;
    // closest_of arguments as (mob, range, origin); it answers closest_oid.
    std::vector<std::tuple<int32_t, Rectangle<int16_t>, Point<int16_t>>> searches;
    int32_t closest_oid = MOB_OID;
    int32_t spirit_level = 0;
    uint64_t next_sequence = 0;
    bool send_ok = true;

    // Keeps the dialogs it is given.
    class TestState : public UIStateNull
    {
        Iterator pre_add(UIElement::Type type, bool, bool) override { return elements.find(type); }
        UIElement* get(UIElement::Type type) override { return elements[type].get(); }

    public:
        EnumMap<UIElement::Type, std::unique_ptr<UIElement>, UIElement::NUM_TYPES> elements;
    };

    // Only the doubled members below are called on these stand-ins.
    template <typename T>
    T& stand_in()
    {
        alignas(T) static unsigned char storage[sizeof(T)];
        return *reinterpret_cast<T*>(storage);
    }
}

// The seam's real builders, prompt and results run against a doubled socket, status line, stage, mobs, skills,
// inventory slots and catch data (catch_info_test reads the real data).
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

        void TypedField::send_inventory(ClientEnvelope& cmd, kitty_game_v1_InventoryArrangement) { send(cmd); }
        void TypedField::use_item(int16_t slot, int32_t item_id) { used.emplace_back(slot, item_id); }
        void TypedField::feed_mount(int16_t slot, int32_t item_id) { fed.emplace_back(slot, item_id); }
        void TypedField::move_item(InventoryType::Id, int16_t, InventoryType::Id, int16_t) {}
        void TypedField::drop_item(InventoryType::Id, int16_t, int32_t) {}
        void TypedField::arrange(InventoryType::Id, bool) {}
    }

    special_items::CatchInfo special_items::catch_info(int32_t item_id)
    {
        return item_id == NET ? CatchInfo{TARGET_MOB, NET_RANGE} : CatchInfo{};
    }

    void messaging::show_status(Text::Color color, const std::string& message) { statuses.emplace_back(color, message); }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    // UINotice and Textfield link these; the White Scroll question never measures text or names items.
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 6); }
    const std::string& ItemData::get_name() const { return name; }

    Stage& Stage::get() { return stand_in<Stage>(); }
    Player& Stage::get_player() { return stand_in<Player>(); }
    MapMobs& Stage::get_mobs() { return stand_in<MapMobs>(); }
    Inventory& Player::get_inventory() { return stand_in<Inventory>(); }
    Skillbook& Player::get_skills() { return stand_in<Skillbook>(); }
    Point<int16_t> MapObject::get_position() const { return OWNER_AT; }
    int32_t Skillbook::get_level(int32_t id) const { return id == SkillId::LEGENDARY_SPIRIT ? spirit_level : 0; }

    int32_t Inventory::get_item_id(InventoryType::Id type, int16_t slot) const
    {
        const auto found = slots.find({type, slot});
        return found == slots.end() ? 0 : found->second;
    }

    int32_t MapMobs::closest_of(int32_t mob_id, Rectangle<int16_t> range, Point<int16_t> origin) const
    {
        searches.emplace_back(mob_id, range, origin);
        return closest_oid;
    }
}

namespace
{
    constexpr auto APPLIED = kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_APPLIED;
    constexpr auto REFUSED = kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_REFUSED;
    constexpr auto MISSED = kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_MISSED;
    constexpr auto UNSPECIFIED = kitty_game_v1_SpecialItemOutcome_SPECIAL_ITEM_OUTCOME_UNSPECIFIED;
    constexpr auto WORN = kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPPED;
    constexpr auto BAG = kitty_game_v1_InventoryKind_INVENTORY_KIND_EQUIPMENT;

    struct Fixture
    {
        test_support::HudFixture hud;
        test_support::InventoryFixture held;
        Fixture()
        {
            UI::get().state = std::make_unique<TestState>();
            commands.clear();
            used.clear();
            fed.clear();
            statuses.clear();
            slots.clear();
            searches.clear();
            closest_oid = MOB_OID;
            spirit_level = 0;
            next_sequence = 0;
            send_ok = true;
            auto& field = TypedField::get();
            field.active_ = true;
            field.special_ = 0;
            field.catching_ = false;
        }
        ~Fixture() { UI::get().state = std::make_unique<UIStateNull>(); }
    };

    UIYesNo* question()
    {
        auto* dialog = dynamic_cast<UIYesNo*>(static_cast<TestState&>(*UI::get().state).elements[UIElement::NOTICE].get());
        return dialog && dialog->is_active() ? dialog : nullptr;
    }

    void answer_yes() { question()->send_key(KeyAction::RETURN, true, false); }
    void answer_escape() { question()->send_key(0, true, true); }

    void stock_scroll()
    {
        slots[{InventoryType::USE, 4}] = SCROLL;
        slots[{InventoryType::EQUIPPED, 1}] = HAT;
        slots[{InventoryType::EQUIP, 3}] = HAT;
    }

    bool sent_catch(const ClientEnvelope& cmd, int32_t item_id, int32_t oid)
    {
        return cmd.which_body == kitty_game_v1_ClientEnvelope_use_catch_item_tag &&
               cmd.body.use_catch_item.item_id == item_id && cmd.body.use_catch_item.monster_object_id == oid;
    }

    bool sent_redeem(const ClientEnvelope& cmd) { return cmd.which_body == kitty_game_v1_ClientEnvelope_redeem_gacha_exp_tag; }

    bool sent_scroll(const ClientEnvelope& cmd, int16_t scroll_slot, kitty_game_v1_InventoryKind kind, int32_t slot,
        bool white)
    {
        const auto& e = cmd.body.enhance_equipment;
        return cmd.which_body == kitty_game_v1_ClientEnvelope_enhance_equipment_tag && e.scroll_slot == scroll_slot &&
               e.scroll_item_id == SCROLL && e.has_target && e.target.inventory_kind == kind && e.target.slot == slot &&
               e.target_item_id == HAT && e.white_scroll == white;
    }
}

TEST_CASE("Catch items are the 227 prefix and scrolls the 204 prefix")
{
    for (int32_t id : {2270000, 2270002, 2279999})
        CHECK(special_items::catch_item(id));
    for (int32_t id : {0, -2270000, 2269999, 2280000, 2000000, 4031868})
        CHECK_FALSE(special_items::catch_item(id));
    for (int32_t id : {2040000, 2043001, 2049999})
        CHECK(special_items::scroll(id));
    for (int32_t id : {0, -2040000, 2039999, 2050000, special_items::WHITE_SCROLL, 2270002})
        CHECK_FALSE(special_items::scroll(id));
}

TEST_CASE("Using a catch item throws it at the closest target monster in its area around the owner")
{
    Fixture fixture;
    inventory_commands::use(7, NET);
    REQUIRE(searches.size() == 1);
    CHECK(std::get<0>(searches[0]) == TARGET_MOB);
    CHECK(std::get<1>(searches[0]) == Rectangle<int16_t>(430, 570, 200, 320));
    CHECK(std::get<2>(searches[0]) == OWNER_AT);
    REQUIRE(commands.size() == 1);
    CHECK(sent_catch(commands[0], NET, MOB_OID));
    CHECK(TypedField::get().special_ == 1);
    CHECK(TypedField::get().catching_);
    CHECK(used.empty());
    CHECK(statuses.empty());
}

TEST_CASE("Other Use items keep their routes")
{
    Fixture fixture;
    inventory_commands::use(3, POTION);
    inventory_commands::use(4, mounts::FOOD);
    inventory_commands::use(5, 2280000);
    CHECK(commands.empty());
    CHECK(searches.empty());
    const std::vector<std::pair<int16_t, int32_t>> expected_used{{3, POTION}, {5, 2280000}}, expected_fed{{4, mounts::FOOD}};
    CHECK(used == expected_used);
    CHECK(fed == expected_fed);
}

TEST_CASE("Without a target monster or catch info nothing is thrown and the owner is told")
{
    Fixture fixture;
    const Status no_target{Text::RED, special_items::NO_TARGET};
    closest_oid = 0;
    special_items::throw_item(NET);
    CHECK(searches.size() == 1);
    special_items::throw_item(2270000); // No info: no search.
    special_items::throw_item(POTION);
    CHECK(searches.size() == 1);
    CHECK(commands.empty());
    CHECK(statuses == std::vector<Status>{no_target, no_target, no_target});
}

TEST_CASE("UseCatchItem needs a catch item, a monster and an active field")
{
    Fixture fixture;
    auto& field = TypedField::get();
    for (int32_t item : {0, POTION, 2269999, 2280000, -NET})
        field.use_catch_item(item, MOB_OID);
    for (int32_t oid : {0, -1, -MOB_OID})
        field.use_catch_item(NET, oid);
    field.active_ = false;
    special_items::throw_item(NET);
    special_items::redeem();
    CHECK(commands.empty());
    CHECK(field.special_ == 0);

    field.active_ = true;
    field.use_catch_item(2279999, 2147483647);
    REQUIRE(commands.size() == 1);
    CHECK(sent_catch(commands[0], 2279999, 2147483647));
}

TEST_CASE("One catch or redemption is pending at a time and only its answer clears it")
{
    Fixture fixture;
    auto& field = TypedField::get();
    special_items::throw_item(NET);
    special_items::throw_item(NET);
    special_items::redeem();
    CHECK(commands.size() == 1);

    field.special_item_result(2, REFUSED); // Another request's answer.
    field.special_item_result(0, REFUSED);
    CHECK(field.special_ == 1);
    CHECK(statuses.empty());

    field.special_item_result(1, APPLIED);
    CHECK(field.special_ == 0);
    special_items::redeem();
    REQUIRE(commands.size() == 2);
    CHECK(sent_redeem(commands[1]));
    CHECK_FALSE(field.catching_);
    field.special_item_result(1, REFUSED); // A repeated answer is ignored.
    CHECK(field.special_ == 2);
    CHECK(statuses.empty());
}

TEST_CASE("An unsent catch or redemption stays retryable")
{
    Fixture fixture;
    send_ok = false;
    special_items::redeem();
    special_items::throw_item(NET);
    CHECK(TypedField::get().special_ == 0);
    send_ok = true;
    special_items::redeem();
    CHECK(commands.size() == 3);
    CHECK(TypedField::get().special_ == 1);
}

TEST_CASE("Catch results: a catch shows nothing more, a miss and a refusal are shown")
{
    Fixture fixture;
    auto& field = TypedField::get();
    const std::pair<kitty_game_v1_SpecialItemOutcome, std::vector<Status>> cases[] = {
        {APPLIED, {}},
        {MISSED, {{Text::RED, special_items::CATCH_MISSED}}},
        {REFUSED, {{Text::RED, special_items::CATCH_REFUSED}}},
        {UNSPECIFIED, {{Text::RED, special_items::CATCH_REFUSED}}},
    };
    for (const auto& [outcome, expected] : cases) {
        statuses.clear();
        special_items::throw_item(NET);
        REQUIRE(sent_catch(commands.back(), NET, MOB_OID));
        field.special_item_result(next_sequence, outcome);
        CHECK(field.special_ == 0);
        CHECK(statuses == expected);
    }
}

TEST_CASE("Redeem results: granted EXP shows nothing more, anything else says nothing is stored")
{
    Fixture fixture;
    auto& field = TypedField::get();
    const Status none{Text::RED, special_items::NO_STORED_EXP};
    const std::pair<kitty_game_v1_SpecialItemOutcome, std::vector<Status>> cases[] = {
        {APPLIED, {}}, {REFUSED, {none}}, {MISSED, {none}}, {UNSPECIFIED, {none}},
    };
    for (const auto& [outcome, expected] : cases) {
        statuses.clear();
        special_items::redeem();
        REQUIRE(sent_redeem(commands.back()));
        field.special_item_result(next_sequence, outcome);
        CHECK(field.special_ == 0);
        CHECK(statuses == expected);
    }
}

TEST_CASE("Scrolling without a White Scroll sends EnhanceEquipment at once")
{
    Fixture fixture;
    stock_scroll();
    inventory_commands::scroll(4, Equipslot::CAP);
    special_items::enhance(4, InventoryType::EQUIP, 3);
    CHECK_FALSE(question());
    REQUIRE(commands.size() == 2);
    CHECK(sent_scroll(commands[0], 4, WORN, -1, false));
    CHECK(sent_scroll(commands[1], 4, BAG, 3, false));
}

TEST_CASE("A held White Scroll is asked about first; Use sets the flag, Escape or Don't use scroll without it")
{
    Fixture fixture;
    stock_scroll();
    test_support::held_items[special_items::WHITE_SCROLL] = 2;
    const std::pair<std::function<void()>, bool> answers[] = {{answer_yes, true}, {answer_escape, false}};
    for (const auto& [answer, white] : answers) {
        commands.clear();
        inventory_commands::scroll(4, Equipslot::CAP);
        CHECK(commands.empty());
        REQUIRE(question());
        answer();
        CHECK_FALSE(question());
        REQUIRE(commands.size() == 1);
        CHECK(sent_scroll(commands[0], 4, WORN, -1, white));

        commands.clear();
        special_items::enhance(4, InventoryType::EQUIP, 3);
        REQUIRE(question());
        answer();
        REQUIRE(commands.size() == 1);
        CHECK(sent_scroll(commands[0], 4, BAG, 3, white));
    }
}

TEST_CASE("A scroll or target that left its slot while the question was open sends nothing")
{
    Fixture fixture;
    stock_scroll();
    test_support::held_items[special_items::WHITE_SCROLL] = 1;
    special_items::enhance(4, InventoryType::EQUIPPED, 1);
    slots.erase({InventoryType::USE, 4});
    answer_yes();
    slots[{InventoryType::USE, 4}] = SCROLL;
    special_items::enhance(4, InventoryType::EQUIP, 3);
    slots.erase({InventoryType::EQUIP, 3});
    answer_escape();
    CHECK(commands.empty());
}

TEST_CASE("EnhanceEquipment needs a held scroll and a worn or bag equipment target")
{
    Fixture fixture;
    auto& field = TypedField::get();
    slots[{InventoryType::USE, 4}] = SCROLL;
    for (auto tab : {InventoryType::EQUIPPED, InventoryType::EQUIP, InventoryType::USE, InventoryType::ETC,
             InventoryType::CASH, InventoryType::SETUP, InventoryType::NONE})
        slots[{tab, 2}] = HAT;
    for (int16_t scroll_slot : {0, -4, 5})
        field.enhance_equipment(scroll_slot, InventoryType::EQUIP, 2, false);
    for (int16_t target : {0, -2, 3})
        field.enhance_equipment(4, InventoryType::EQUIP, target, false);
    for (auto tab : {InventoryType::USE, InventoryType::ETC, InventoryType::CASH, InventoryType::SETUP, InventoryType::NONE})
        field.enhance_equipment(4, tab, 2, true);
    CHECK(commands.empty());

    field.enhance_equipment(4, InventoryType::EQUIPPED, 2, true);
    field.enhance_equipment(4, InventoryType::EQUIP, 2, false);
    REQUIRE(commands.size() == 2);
    CHECK(sent_scroll(commands[0], 4, WORN, -2, true));
    CHECK(sent_scroll(commands[1], 4, BAG, 2, false));
}

TEST_CASE("Legendary Spirit is known from its skill level, and the target hint is a white status line")
{
    Fixture fixture;
    CHECK_FALSE(special_items::spirit());
    spirit_level = 1;
    CHECK(special_items::spirit());
    special_items::ask_target();
    CHECK(statuses == std::vector<Status>{{Text::WHITE, special_items::CHOOSE_TARGET}});
}
