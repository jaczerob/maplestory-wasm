#include "client/Constants.h"
#include "client/IO/Components/UIHudLayout.h"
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

    TouchHudLayout control_layout()
    {
        TouchHudLayout layout;
        layout.movement = {20, 152, 170, 302};
        layout.talk = {310, 354, 258, 302};
        layout.loot = {362, 406, 258, 302};
        layout.jump = {414, 470, 246, 302};
        layout.attack = {478, 542, 238, 302};
        return layout;
    }
}

TEST_CASE("Movement slides between actions while a second finger jumps")
{
    landscape();
    UITouchControls controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    const auto touch = [&](int id, TouchPhase phase, Point<int16_t> position) {
        return controls.handle_pointer(id, phase, position, layout, true, dispatch);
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
    UITouchControls controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    const auto touch = [&](int id, TouchPhase phase, Point<int16_t> position) {
        return controls.handle_pointer(id, phase, position, layout, true, dispatch);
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
    UITouchControls controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto reject = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return false;
    };

    CHECK(controls.handle_pointer(1, TouchPhase::Down, {442, 274}, layout, true, reject));
    CHECK(controls.captures_pointer(1));
    CHECK_FALSE(controls.holds(KeyAction::JUMP));
    CHECK(controls.handle_pointer(1, TouchPhase::Up, {442, 274}, layout, true, reject));
    landscape(false);
    CHECK_FALSE(controls.handle_pointer(2, TouchPhase::Down, {442, 274}, layout, true, reject));
    CHECK((events == std::vector<ActionEvent>{{KeyAction::JUMP, true}}));
}

TEST_CASE("Talk only captures an eligible touch and dispatches once")
{
    landscape();
    UITouchControls controls;
    const auto layout = control_layout();
    std::vector<ActionEvent> events;
    const auto dispatch = [&](KeyAction::Id action, bool down) {
        events.emplace_back(action, down);
        return true;
    };

    CHECK_FALSE(controls.handle_pointer(1, TouchPhase::Down, {332, 280}, layout, false, dispatch));
    CHECK(controls.handle_pointer(1, TouchPhase::Down, {332, 280}, layout, true, dispatch));
    CHECK(controls.handle_pointer(1, TouchPhase::Up, {332, 280}, layout, false, dispatch));
    CHECK(controls.handle_pointer(2, TouchPhase::Down, {384, 280}, layout, false, dispatch));
    CHECK(controls.handle_pointer(2, TouchPhase::Cancel, {}, layout, false, dispatch));
    CHECK((events == std::vector<ActionEvent>{{KeyAction::NPCCHAT, true}, {KeyAction::PICKUP, true},
        {KeyAction::PICKUP, false}}));
}
