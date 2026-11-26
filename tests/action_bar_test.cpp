#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Character/Inventory/Inventory.h"
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIActionBar.h"

using namespace jrc;

namespace
{
    constexpr int32_t SKILL = 1001004;

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    Keyboard::Quickslots slots(size_t count)
    {
        Keyboard::Quickslots keys;
        for (size_t i = 0; i < count; ++i) keys.push_back(static_cast<uint8_t>(i + 2));
        return keys;
    }

    void desktop(bool touch = false)
    {
        Constants::set_viewport_metrics(1280, 720, 1);
        Constants::set_usable_ui(0, 0, 1280, 720, touch, false);
    }

    // A dragged skill or action icon.
    class Dropped : public Icon::Type
    {
    public:
        explicit Dropped(Keyboard::Mapping value) : mapping(value) {}
        void drop_on_stage() const override {}
        void drop_on_equips(Equipslot::Id) const override {}
        void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}
        Keyboard::Mapping get_key_mapping() const override { return mapping; }

    private:
        Keyboard::Mapping mapping;
    };

    Icon dropped(Keyboard::Mapping mapping)
    {
        return Icon(std::make_unique<Dropped>(mapping), {}, -1);
    }
}

TEST_CASE("Action bar activates a clicked binding once per press and ignores releases")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    keyboard.assign(keyboard.get_quickslots()[0], static_cast<uint8_t>(KeyType::ACTION), KeyAction::JUMP);
    keyboard.assign(keyboard.get_quickslots()[1], static_cast<uint8_t>(KeyType::SKILL), SKILL);
    int32_t cooldown = 0;
    UIActionBar bar(keyboard, nullptr, [&](int32_t) { return cooldown; });
    const auto layout = UnifiedHudLayout::current();

    REQUIRE(bar.is_in_range(center(layout.action_cells[0])));
    CHECK(bar.slot_at(center(layout.action_cells[0])) == 0);
    CHECK(bar.send_cursor(false, center(layout.action_cells[0])).state == Cursor::CANCLICK);
    CHECK(test_support::sent_actions.empty());

    test_support::cursor_press_id = 2;
    CHECK(bar.send_cursor(true, center(layout.action_cells[0])).handled);
    CHECK(bar.send_cursor(true, center(layout.action_cells[0])).handled);
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{
        {KeyType::ACTION, KeyAction::JUMP, true}, {KeyType::ACTION, KeyAction::JUMP, false}}));

    test_support::sent_actions.clear();
    test_support::cursor_press_id = 3;
    bar.send_cursor(true, center(layout.action_cells[1]));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{{KeyType::SKILL, SKILL, true}}));

    test_support::sent_actions.clear();
    cooldown = 4;
    test_support::cursor_press_id = 4;
    bar.send_cursor(true, center(layout.action_cells[1]));
    test_support::cursor_press_id = 5;
    bar.send_cursor(true, center(layout.action_cells[2]));
    CHECK(test_support::sent_actions.empty());

    CHECK_FALSE(bar.is_in_range({0, 0}));
    CHECK(bar.slot_at({0, 0}) == -1);

    desktop(true);
    bar.update();
    test_support::cursor_press_id = 6;
    CHECK_FALSE(bar.is_in_range(center(layout.action_cells[0])));
    CHECK(bar.slot_at(center(layout.action_cells[0])) == -1);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Action bar pages across 24 saved slots and wraps; one page hides the arrows")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(24)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();
    const auto cell = center(layout.action_cells[0]);
    REQUIRE(bar.is_in_range(center(layout.action_next)));

    test_support::cursor_press_id = 2;
    bar.send_cursor(true, center(layout.action_next));
    CHECK(bar.slot_at(cell) == 12);
    test_support::cursor_press_id = 3;
    bar.send_cursor(true, center(layout.action_next));
    CHECK(bar.slot_at(cell) == 0);
    test_support::cursor_press_id = 4;
    bar.send_cursor(true, center(layout.action_prev));
    CHECK(bar.slot_at(cell) == 12);
    bar.update();
    CHECK(bar.slot_at(cell) == 12);

    REQUIRE(keyboard.set_quickslots(slots(8)));
    bar.update();
    CHECK(bar.slot_at(cell) == 0);
    CHECK(bar.slot_at(center(layout.action_cells[8])) == -1);
    CHECK_FALSE(bar.is_in_range(center(layout.action_next)));
    test_support::cursor_press_id = 5;
    bar.send_cursor(true, center(layout.action_next));
    CHECK(bar.slot_at(cell) == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Dropping a skill or item on a cell binds that quickslot; other drops do nothing")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();

    bar.send_icon(dropped({KeyType::SKILL, SKILL}), center(layout.action_cells[3]));
    bar.send_icon(dropped({KeyType::ITEM, 2000000}), center(layout.action_cells[4]));
    bar.send_icon(dropped({KeyType::ACTION, KeyAction::JUMP}), center(layout.action_cells[5]));
    bar.send_icon(dropped({KeyType::SKILL, SKILL}), {0, 0});
    CHECK((test_support::bound_quickslots == std::vector<std::pair<uint8_t, Keyboard::Mapping>>{
        {5, {KeyType::SKILL, SKILL}}, {6, {KeyType::ITEM, 2000000}}}));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Action bar cells draw generated style panels and skip drawing when touch-first")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    UIActionBar bar(keyboard, nullptr, {});
    bar.draw(1.0f);
    const auto layout = UnifiedHudLayout::current();
    REQUIRE(test_support::rgba_draws.size() == 2 * UnifiedHudLayout::ACTION_CELLS);
    CHECK(test_support::rgba_draws[0].bounds == layout.action_cells[0]);
    CHECK(test_support::rgba_draws[0].id == test_support::rgba_draws[2].id);

    test_support::rgba_draws.clear();
    desktop(true);
    bar.update();
    bar.draw(1.0f);
    CHECK(test_support::rgba_draws.empty());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
