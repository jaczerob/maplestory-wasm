#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Character/Inventory/Inventory.h"
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UITouchControls.h"

#include <doctest/doctest.h>

#include <utility>
#include <vector>

namespace
{
    using namespace jrc;
    using ActionEvent = std::pair<KeyAction::Id, bool>;

    void landscape(bool touch = true)
    {
        Constants::set_viewport_metrics(568, 320, 1);
        Constants::set_usable_ui(12, 0, 556, 320, touch, false);
    }

    UnifiedHudLayout control_layout()
    {
        UnifiedHudLayout layout;
        layout.joystick = {20, 152, 170, 302};
        layout.talk = {310, 354, 258, 302};
        layout.pickup = {362, 406, 258, 302};
        layout.jump = {414, 470, 246, 302};
        layout.attack = {478, 542, 238, 302};
        return layout;
    }

    bool no_slot(KeyType::Id, int32_t, bool) { return false; }

    // Controls without quickslots, for the movement and action cases.
    struct Controls
    {
        Keyboard keyboard;
        UITouchControls controls{keyboard, nullptr, {}};
    };
}

TEST_CASE("Movement slides between actions while a second finger jumps")
{
    landscape();
    Controls fixture;
    auto& controls = fixture.controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    const auto touch = [&](int id, TouchPhase phase, Point<int16_t> position) {
        return controls.handle_pointer(id, phase, position, layout, true, dispatch, no_slot);
    };
    CHECK(touch(1, TouchPhase::Down, {130, 236}));
    CHECK(touch(2, TouchPhase::Down, {442, 274}));
    CHECK(touch(1, TouchPhase::Move, {86, 192}));
    CHECK(touch(3, TouchPhase::Down, {42, 236}));
    CHECK(touch(3, TouchPhase::Move, {86, 280}));
    CHECK(touch(2, TouchPhase::Move, {510, 270}));
    CHECK(touch(2, TouchPhase::Up, {290, 150}));
    CHECK(controls.holds(KeyAction::UP));
    CHECK_FALSE(controls.holds(KeyAction::JUMP));
    CHECK(touch(1, TouchPhase::Move, {86, 236}));
    CHECK_FALSE(controls.holds(KeyAction::UP));
    CHECK(touch(1, TouchPhase::Move, {442, 274}));
    CHECK(controls.captures_pointer(1));
    CHECK(touch(1, TouchPhase::Move, {130, 236}));
    CHECK(touch(1, TouchPhase::Cancel, {}));
    CHECK_FALSE(controls.captures_pointer(1));
    CHECK(touch(3, TouchPhase::Move, {86, 280}));
    CHECK(touch(3, TouchPhase::Up, {86, 280}));
    CHECK_FALSE(touch(4, TouchPhase::Down, {290, 150}));
    CHECK((events == std::vector<ActionEvent>{{KeyAction::RIGHT, true}, {KeyAction::JUMP, true},
        {KeyAction::RIGHT, false}, {KeyAction::UP, true}, {KeyAction::JUMP, false},
        {KeyAction::UP, false}, {KeyAction::RIGHT, true}, {KeyAction::RIGHT, false}}));
}

TEST_CASE("Shared touch holds release once when the last finger or modal ends them")
{
    landscape();
    Controls fixture;
    auto& controls = fixture.controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    const auto touch = [&](int id, TouchPhase phase, Point<int16_t> position) {
        return controls.handle_pointer(id, phase, position, layout, true, dispatch, no_slot);
    };
    CHECK(touch(1, TouchPhase::Down, {510, 270}));
    CHECK(touch(2, TouchPhase::Down, {510, 270}));
    CHECK(touch(1, TouchPhase::Up, {510, 270}));
    CHECK(controls.holds(KeyAction::ATTACK));
    CHECK(touch(3, TouchPhase::Down, {42, 236}));
    controls.release_all(dispatch);
    CHECK_FALSE(touch(2, TouchPhase::Cancel, {}));
    CHECK_FALSE(controls.holds(KeyAction::LEFT));
    CHECK_FALSE(controls.holds(KeyAction::ATTACK));
    controls.release_all(dispatch);
    CHECK((events == std::vector<ActionEvent>{{KeyAction::ATTACK, true}, {KeyAction::LEFT, true},
        {KeyAction::LEFT, false}, {KeyAction::ATTACK, false}}));
}

TEST_CASE("Blocked and mouse-first gameplay create no touch holds")
{
    landscape();
    Controls fixture;
    auto& controls = fixture.controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto reject = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return false;
    };

    CHECK(controls.handle_pointer(1, TouchPhase::Down, {442, 274}, layout, true, reject, no_slot));
    CHECK(controls.captures_pointer(1));
    CHECK_FALSE(controls.holds(KeyAction::JUMP));
    CHECK(controls.handle_pointer(1, TouchPhase::Up, {442, 274}, layout, true, reject, no_slot));
    landscape(false);
    CHECK_FALSE(controls.handle_pointer(2, TouchPhase::Down, {442, 274}, layout, true, reject, no_slot));
    CHECK((events == std::vector<ActionEvent>{{KeyAction::JUMP, true}}));
}

TEST_CASE("Talk only captures an eligible touch and dispatches once")
{
    landscape();
    Controls fixture;
    auto& controls = fixture.controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    CHECK_FALSE(controls.handle_pointer(1, TouchPhase::Down, {332, 280}, layout, false, dispatch, no_slot));
    CHECK(controls.handle_pointer(1, TouchPhase::Down, {332, 280}, layout, true, dispatch, no_slot));
    CHECK(controls.handle_pointer(1, TouchPhase::Up, {332, 280}, layout, false, dispatch, no_slot));
    CHECK(controls.handle_pointer(2, TouchPhase::Down, {384, 280}, layout, false, dispatch, no_slot));
    CHECK(controls.handle_pointer(2, TouchPhase::Cancel, {}, layout, false, dispatch, no_slot));
    CHECK((events == std::vector<ActionEvent>{{KeyAction::NPCCHAT, true}, {KeyAction::PICKUP, true},
        {KeyAction::PICKUP, false}}));
}

namespace
{
    constexpr int32_t RED_POTION = 2000000;
    constexpr int32_t SKILL = 1001004;

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    // Keys 2..count+1 with an HP potion at quickslot 1 and a skill and an action on 0 and 2.
    struct Quickslots
    {
        test_support::HudFixture hud;
        test_support::InventoryFixture items;
        Keyboard keyboard;
        Inventory inventory;
        UnifiedHudLayout layout;
        std::unique_ptr<UITouchControls> controls;
        std::vector<ActionEvent> events;

        explicit Quickslots(size_t count)
        {
            Keyboard::Quickslots keys;
            for (size_t i = 0; i < count; ++i) keys.push_back(static_cast<uint8_t>(i + 2));
            REQUIRE(keyboard.set_quickslots(keys));
            keyboard.assign(keys[0], static_cast<uint8_t>(KeyType::SKILL), SKILL);
            keyboard.assign(keys[1], static_cast<uint8_t>(KeyType::ITEM), RED_POTION);
            keyboard.assign(keys[2], static_cast<uint8_t>(KeyType::ACTION), KeyAction::JUMP);
            test_support::hp_potions = {RED_POTION};
            test_support::held_items = {{RED_POTION, 5}};
            landscape();
            layout = UnifiedHudLayout::current();
            REQUIRE(layout.skill_count >= 4);
            controls = std::make_unique<UITouchControls>(keyboard, &inventory, [](int32_t) { return 0; });
            controls->update(layout);
        }

        bool touch(int id, TouchPhase phase, Point<int16_t> position)
        {
            return controls->handle_pointer(id, phase, position, layout, true,
                [this](KeyAction::Id action, bool down) {
                    events.emplace_back(action, down);
                    return true;
                },
                [](KeyType::Id type, int32_t action, bool pressed) {
                    test_support::sent_actions.emplace_back(type, action, pressed);
                    return true;
                });
        }
    };
}

TEST_CASE("A touch quickslot tap activates once when released inside its cell")
{
    Quickslots fixture(12);
    const auto skill = center(fixture.layout.skills[0]);
    CHECK(fixture.touch(1, TouchPhase::Down, skill));
    CHECK(fixture.controls->captures_pointer(1));
    CHECK(test_support::sent_actions.empty());
    CHECK(fixture.touch(1, TouchPhase::Move, skill));
    CHECK(fixture.touch(1, TouchPhase::Up, skill));
    CHECK_FALSE(fixture.controls->captures_pointer(1));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{{KeyType::SKILL, SKILL, true}}));

    test_support::sent_actions.clear();
    CHECK(fixture.touch(2, TouchPhase::Down, center(fixture.layout.skills[1])));
    CHECK(fixture.touch(2, TouchPhase::Up, center(fixture.layout.skills[1])));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{
        {KeyType::ACTION, KeyAction::JUMP, true}, {KeyType::ACTION, KeyAction::JUMP, false}}));

    test_support::sent_actions.clear();
    CHECK(fixture.touch(3, TouchPhase::Down, center(fixture.layout.potion)));
    CHECK(fixture.touch(3, TouchPhase::Up, center(fixture.layout.potion)));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{{KeyType::ITEM, RED_POTION, true}}));
    CHECK(fixture.events.empty());
}

TEST_CASE("Stale viewports, moving off, cancellation, and rebinding reject touch quickslot taps")
{
    Quickslots fixture(12);
    const auto skill = center(fixture.layout.skills[0]);

    CHECK(fixture.touch(1, TouchPhase::Down, skill));
    Constants::set_usable_ui(12, 0, 556, 320, true, false);
    CHECK(fixture.touch(1, TouchPhase::Up, skill));

    CHECK(fixture.touch(2, TouchPhase::Down, skill));
    CHECK(fixture.touch(2, TouchPhase::Move, center(fixture.layout.attack)));
    CHECK(fixture.touch(2, TouchPhase::Move, skill));
    CHECK(fixture.touch(2, TouchPhase::Up, skill));

    CHECK(fixture.touch(3, TouchPhase::Down, skill));
    CHECK(fixture.touch(3, TouchPhase::Cancel, {}));
    CHECK_FALSE(fixture.controls->captures_pointer(3));

    CHECK(fixture.touch(4, TouchPhase::Down, skill));
    fixture.keyboard.assign(fixture.keyboard.get_quickslots()[0], static_cast<uint8_t>(KeyType::SKILL), SKILL + 1);
    CHECK(fixture.touch(4, TouchPhase::Up, skill));

    CHECK(fixture.touch(5, TouchPhase::Down, skill));
    fixture.controls->release_all([](KeyAction::Id, bool) { return true; });
    CHECK_FALSE(fixture.touch(5, TouchPhase::Up, skill));
    CHECK(test_support::sent_actions.empty());

    test_support::held_items.clear();
    CHECK(fixture.touch(6, TouchPhase::Down, center(fixture.layout.potion)));
    CHECK(fixture.touch(6, TouchPhase::Up, center(fixture.layout.potion)));
    CHECK(test_support::sent_actions.empty());
}

TEST_CASE("The page button cycles skill pages around the fixed potion and wraps")
{
    Quickslots paged(24);
    const auto first = center(paged.layout.skills[0]);
    CHECK(paged.touch(1, TouchPhase::Down, center(paged.layout.page)));
    CHECK(paged.touch(1, TouchPhase::Up, center(paged.layout.page)));
    CHECK(paged.touch(2, TouchPhase::Down, first));
    CHECK(paged.touch(2, TouchPhase::Up, first));
    CHECK(test_support::sent_actions.empty());

    for (size_t page = 1; page * paged.layout.skill_count < 23; ++page)
    {
        CHECK(paged.touch(3, TouchPhase::Down, center(paged.layout.page)));
        CHECK(paged.touch(3, TouchPhase::Up, center(paged.layout.page)));
    }
    CHECK(paged.touch(4, TouchPhase::Down, first));
    CHECK(paged.touch(4, TouchPhase::Up, first));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{{KeyType::SKILL, SKILL, true}}));
}

TEST_CASE("Dropping a skill on a touch quickslot binds it; drops elsewhere are refused")
{
    Quickslots fixture(12);
    class Dropped : public Icon::Type
    {
    public:
        void drop_on_stage() const override {}
        void drop_on_equips(Equipslot::Id) const override {}
        void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}
        Keyboard::Mapping get_key_mapping() const override { return {KeyType::SKILL, SKILL + 2}; }
    };
    const Icon icon(std::make_unique<Dropped>(), {}, -1);
    CHECK(fixture.controls->send_icon(icon, center(fixture.layout.skills[1]), fixture.layout));
    CHECK_FALSE(fixture.controls->send_icon(icon, center(fixture.layout.page), fixture.layout));
    CHECK_FALSE(fixture.controls->send_icon(icon, center(fixture.layout.attack), fixture.layout));
    CHECK((test_support::bound_quickslots == std::vector<std::pair<uint8_t, Keyboard::Mapping>>{
        {4, {KeyType::SKILL, SKILL + 2}}}));
}

TEST_CASE("Touch buttons draw generated circles only for touch-first play")
{
    Quickslots fixture(12);
    fixture.controls->draw(fixture.layout, true);
    CHECK(test_support::rgba_draws.size() >= 2 * (5 + fixture.layout.skill_count));
    test_support::rgba_draws.clear();
    landscape(false);
    fixture.controls->draw(fixture.layout, true);
    CHECK(test_support::rgba_draws.empty());
}
