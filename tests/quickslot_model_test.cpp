#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Character/Inventory/Inventory.h"
#include "client/IO/Components/QuickslotModel.h"
#include "client/IO/Components/UIStyle.h"

#include <map>
#include <numeric>
#include <vector>

using namespace jrc;

namespace
{
    constexpr int32_t RED_POTION = 2000000;
    constexpr int32_t BLUE_POTION = 2000003;
    constexpr int32_t SWORD = 1302000;
    constexpr int32_t SKILL = 1001004;

    // Quickslots 0..count-1 bound to keys 2..count+1.
    Keyboard::Quickslots slots(size_t count)
    {
        Keyboard::Quickslots keys;
        for (size_t i = 0; i < count; ++i) keys.push_back(static_cast<uint8_t>(i + 2));
        return keys;
    }

    void bind(Keyboard& keyboard, size_t slot, KeyType::Id type, int32_t action)
    {
        keyboard.assign(keyboard.get_quickslots()[slot], static_cast<uint8_t>(type), action);
    }
}

TEST_CASE("Quickslot model reports counts, cooldowns, and usability from current bindings")
{
    test_support::HudFixture hud;
    test_support::InventoryFixture items;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    bind(keyboard, 0, KeyType::ITEM, RED_POTION);
    bind(keyboard, 1, KeyType::ITEM, BLUE_POTION);
    bind(keyboard, 2, KeyType::ITEM, SWORD);
    bind(keyboard, 3, KeyType::SKILL, SKILL);
    bind(keyboard, 4, KeyType::SKILL, SKILL + 1);
    bind(keyboard, 5, KeyType::ACTION, KeyAction::JUMP);
    bind(keyboard, 6, KeyType::MENU, KeyAction::INVENTORY);
    bind(keyboard, 7, KeyType::FACE, 100);
    test_support::held_items = {{RED_POTION, 3}, {SWORD, 1}};
    Inventory inventory;
    std::map<int32_t, int32_t> cooldowns{{SKILL, 5}};
    QuickslotModel model(keyboard, &inventory, [&](int32_t skill) { return cooldowns[skill]; });

    REQUIRE(model.size() == 12);
    CHECK(model.key(0) == 2);
    CHECK(model.mapping(3) == Keyboard::Mapping(KeyType::SKILL, SKILL));
    CHECK(model.count(0) == 3);
    CHECK(model.count(1) == 0);
    CHECK(model.count(3) == -1);
    CHECK(model.cooldown(3) == 5);
    CHECK(model.cooldown(4) == 0);
    CHECK(model.cooldown(0) == 0);

    CHECK(model.usable(0));
    CHECK_FALSE(model.usable(1));
    CHECK_FALSE(model.usable(2));
    CHECK_FALSE(model.usable(3));
    CHECK(model.usable(4));
    CHECK(model.usable(5));
    CHECK(model.usable(6));
    CHECK(model.usable(7));
    CHECK_FALSE(model.usable(8));
    CHECK_FALSE(model.usable(99));
    CHECK(model.key(99) == 0);

    cooldowns[SKILL] = 0;
    test_support::held_items[BLUE_POTION] = 1;
    CHECK(model.usable(3));
    CHECK(model.usable(1));

    bind(keyboard, 8, KeyType::SKILL, SKILL);
    CHECK(model.mapping(8).type == KeyType::NONE);
    model.update();
    CHECK(model.mapping(8) == Keyboard::Mapping(KeyType::SKILL, SKILL));
    CHECK(model.icon(8) != nullptr);
    CHECK(model.icon(9) == nullptr);
    // Actions, menus, and emotes have no KeyConfig art; they draw our glyphs instead.
    for (size_t slot : {5, 6, 7}) CHECK(model.icon(slot) == nullptr);

    QuickslotModel without_inventory(keyboard, nullptr, {});
    CHECK(without_inventory.count(0) == 0);
    CHECK_FALSE(without_inventory.usable(0));
    CHECK(without_inventory.cooldown(3) == 0);
}

TEST_CASE("Pager covers 8, 12, and 24 saved slots and wraps in both directions")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    QuickslotPager pager;
    for (const size_t count : {8u, 12u})
    {
        REQUIRE(keyboard.set_quickslots(slots(count)));
        QuickslotModel model(keyboard, nullptr, {});
        pager.refresh(model, 12);
        CHECK_FALSE(pager.paged());
        CHECK(pager.slot_at(0) == 0);
        CHECK(pager.slot_at(count - 1) == static_cast<int>(count) - 1);
        CHECK(pager.slot_at(count) == -1);
        pager.step(model, 1);
        CHECK(pager.slot_at(0) == 0);
    }

    REQUIRE(keyboard.set_quickslots(slots(24)));
    QuickslotModel model(keyboard, nullptr, {});
    pager.refresh(model, 12);
    CHECK(pager.paged());
    CHECK(pager.slot_at(11) == 11);
    CHECK(pager.slot_at(12) == -1);
    pager.step(model, 1);
    CHECK(pager.slot_at(0) == 12);
    CHECK(pager.slot_at(11) == 23);
    pager.step(model, 1);
    CHECK(pager.slot_at(0) == 0);
    pager.step(model, -1);
    CHECK(pager.slot_at(0) == 12);

    QuickslotPager around_potion;
    around_potion.refresh(model, 5, {3});
    CHECK(around_potion.slot_at(3) == 4);
    around_potion.step(model, -1);
    CHECK(around_potion.slot_at(0) == 21);
    CHECK(around_potion.slot_at(1) == 22);
    CHECK(around_potion.slot_at(2) == 23);
    CHECK(around_potion.slot_at(3) == -1);
    around_potion.step(model, 1);
    CHECK(around_potion.slot_at(3) == 4);
}

TEST_CASE("Pager leaves out every excluded slot and ignores exclusions outside the model")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    QuickslotModel model(keyboard, nullptr, {});
    QuickslotPager pager;
    pager.refresh(model, 4, {0, 2, 5, 11, 40, -1});
    CHECK(pager.page_count() == 2);
    for (const auto [cell, slot] : {std::pair{0, 1}, std::pair{1, 3}, std::pair{2, 4}, std::pair{3, 6}})
        CHECK(pager.slot_at(cell) == slot);
    pager.step(model, 1);
    CHECK(pager.slot_at(0) == 7);
    CHECK(pager.slot_at(3) == 10);

    // Excluding everything leaves one empty page.
    std::vector<int> all(12);
    std::iota(all.begin(), all.end(), 0);
    pager.refresh(model, 4, all);
    CHECK_FALSE(pager.paged());
    CHECK(pager.page_count() == 1);
    CHECK(pager.slot_at(0) == -1);
}

TEST_CASE("Page dots draw one centred dot per page with only the current one orange")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    QuickslotModel model(keyboard, nullptr, {});
    QuickslotPager pager;
    pager.refresh(model, 5);
    pager.step(model, 1);
    REQUIRE(pager.page_count() == 3);
    const auto orange = [](const auto& draw) {
        return draw.color.r() == UIStyle::ORANGE.r() && draw.color.g() == UIStyle::ORANGE.g() &&
            draw.color.b() == UIStyle::ORANGE.b();
    };
    pager.draw_dots({100, 200, 50, 50}, 6);
    // Each dot draws a shadow and a fill: three 6 px dots with 6 px gaps span 30 px centred on 150.
    const auto& draws = test_support::rgba_draws;
    REQUIRE(draws.size() == 6);
    CHECK(draws[1].bounds == Rectangle<int16_t>(135, 141, 50, 56));
    CHECK_FALSE(orange(draws[1]));
    CHECK(draws[3].bounds == Rectangle<int16_t>(147, 153, 50, 56));
    CHECK(orange(draws[3]));
    CHECK(draws[5].bounds == Rectangle<int16_t>(159, 165, 50, 56));
    CHECK_FALSE(orange(draws[5]));
}

TEST_CASE("Pager keeps its first binding when quickslots are reordered")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    QuickslotModel model(keyboard, nullptr, {});
    QuickslotPager pager;
    pager.refresh(model, 4);
    pager.step(model, 1);
    REQUIRE(pager.slot_at(0) == 4);
    const auto first_key = model.key(4);

    auto moved = slots(12);
    std::rotate(moved.begin(), moved.begin() + 2, moved.end());
    REQUIRE(keyboard.set_quickslots(moved));
    model.update();
    pager.refresh(model, 4);
    REQUIRE(model.key(2) == first_key);
    CHECK(pager.slot_at(0) == 0);
    CHECK(pager.slot_at(2) == 2);

    pager.refresh(model, 4, {0});
    CHECK(pager.slot_at(1) == 2);
}

TEST_CASE("Activation presses once, releases only actions, and binding accepts skills and items")
{
    test_support::HudFixture hud;
    test_support::InventoryFixture items;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(8)));
    bind(keyboard, 0, KeyType::ACTION, KeyAction::JUMP);
    bind(keyboard, 1, KeyType::ITEM, RED_POTION);
    bind(keyboard, 2, KeyType::SKILL, SKILL);
    test_support::held_items = {{RED_POTION, 1}};
    Inventory inventory;
    QuickslotModel model(keyboard, &inventory, [](int32_t) { return 0; });
    const auto send = [](KeyType::Id type, int32_t action, bool pressed) {
        test_support::sent_actions.emplace_back(type, action, pressed);
        return true;
    };

    CHECK(model.activate(0, send));
    CHECK(model.activate(1, send));
    CHECK(model.activate(2, send));
    CHECK_FALSE(model.activate(3, send));
    CHECK_FALSE(model.activate(30, send));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{
        {KeyType::ACTION, KeyAction::JUMP, true}, {KeyType::ACTION, KeyAction::JUMP, false},
        {KeyType::ITEM, RED_POTION, true}, {KeyType::SKILL, SKILL, true}}));

    test_support::sent_actions.clear();
    CHECK(model.activate(0, [](KeyType::Id type, int32_t action, bool pressed) {
        test_support::sent_actions.emplace_back(type, action, pressed);
        return false;
    }));
    CHECK(test_support::sent_actions.size() == 1);

    CHECK(model.bind(4, {KeyType::SKILL, SKILL}));
    CHECK(model.bind(5, {KeyType::ITEM, RED_POTION}));
    CHECK_FALSE(model.bind(6, {KeyType::ACTION, KeyAction::JUMP}));
    CHECK_FALSE(model.bind(6, {}));
    CHECK_FALSE(model.bind(8, {KeyType::SKILL, SKILL}));
    CHECK((test_support::bound_quickslots == std::vector<std::pair<uint8_t, Keyboard::Mapping>>{
        {6, {KeyType::SKILL, SKILL}}, {7, {KeyType::ITEM, RED_POTION}}}));
}

TEST_CASE("Cooldown fraction is the remaining share of the longest cooldown seen for that skill")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(8)));
    bind(keyboard, 0, KeyType::SKILL, SKILL);
    bind(keyboard, 1, KeyType::SKILL, SKILL);
    bind(keyboard, 2, KeyType::SKILL, SKILL + 1);
    bind(keyboard, 3, KeyType::ACTION, KeyAction::JUMP);
    int32_t remaining = 0;
    QuickslotModel model(keyboard, nullptr, [&](int32_t skill) { return skill == SKILL ? remaining : 0; });

    CHECK(model.cooldown_fraction(0) == 0.0f);
    remaining = 10;
    CHECK(model.cooldown_fraction(0) == 1.0f);
    model.update();
    remaining = 4;
    CHECK(model.cooldown_fraction(0) == doctest::Approx(0.4f));
    CHECK(model.cooldown_fraction(1) == doctest::Approx(0.4f));
    model.update();
    remaining = 12;
    CHECK(model.cooldown_fraction(0) == 1.0f);

    CHECK(model.cooldown_fraction(2) == 0.0f);
    CHECK(model.cooldown_fraction(3) == 0.0f);
    CHECK(model.cooldown_fraction(5) == 0.0f);
    CHECK(model.cooldown_fraction(99) == 0.0f);

    // A finished cooldown forgets its length, so the next one starts a full sweep.
    remaining = 0;
    model.update();
    remaining = 3;
    CHECK(model.cooldown_fraction(0) == 1.0f);
}

TEST_CASE("Pager reports the current page and page count")
{
    test_support::HudFixture hud;
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(24)));
    QuickslotModel model(keyboard, nullptr, {});
    QuickslotPager pager;
    pager.refresh(model, 12);
    CHECK(pager.page() == 0);
    CHECK(pager.page_count() == 2);
    pager.step(model, 1);
    CHECK(pager.page() == 1);

    REQUIRE(keyboard.set_quickslots(slots(12)));
    model.update();
    pager.refresh(model, 12);
    CHECK(pager.page() == 0);
    CHECK(pager.page_count() == 1);
}

TEST_CASE("Action, menu, and emote bindings map to our glyphs; skills, items, and empty keys to none")
{
    using Glyph = UIIcons::Glyph;
    CHECK(binding_glyph({KeyType::ACTION, KeyAction::ATTACK}) == Glyph::SWORD);
    CHECK(binding_glyph({KeyType::ACTION, KeyAction::JUMP}) == Glyph::JUMP);
    CHECK(binding_glyph({KeyType::ACTION, KeyAction::PICKUP}) == Glyph::PICKUP);
    CHECK(binding_glyph({KeyType::ACTION, KeyAction::NPCCHAT}) == Glyph::TALK);
    CHECK(binding_glyph({KeyType::ACTION, KeyAction::SIT}) == Glyph::SIT);
    CHECK(binding_glyph({KeyType::MENU, KeyAction::INVENTORY}) == Glyph::INVENTORY);
    CHECK(binding_glyph({KeyType::MENU, KeyAction::SKILLBOOK}) == Glyph::SKILLS);
    CHECK(binding_glyph({KeyType::MENU, KeyAction::CHATALL}) == Glyph::TALK);
    CHECK(binding_glyph({KeyType::MENU, KeyAction::GMSMEDALS}) == Glyph::MENU);
    CHECK(binding_glyph({KeyType::FACE, 103}) == Glyph::FACE);
    CHECK_FALSE(binding_glyph({KeyType::SKILL, SKILL}).has_value());
    CHECK_FALSE(binding_glyph({KeyType::ITEM, RED_POTION}).has_value());
    CHECK_FALSE(binding_glyph({}).has_value());
}
