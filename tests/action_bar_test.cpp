#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Character/Inventory/Inventory.h"
#include "client/Constants.h"
#include "client/IO/Components/PanelControls.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIActionBar.h"

#include <algorithm>

using namespace jrc;

namespace
{
    constexpr int32_t SKILL = 1001004;
    constexpr int32_t POTION = 2000000;
    constexpr Color FLASH{0xEE754666u};

    bool same(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b() && a.a() == b.a();
    }

    // True when the draws in color inside bounds cover exactly bounds (a rounded fill is several draws).
    bool drawn(const Rectangle<int16_t>& bounds, const Color& color)
    {
        int l = 32767, t = 32767, r = -32768, b = -32768;
        for (const auto& draw : test_support::rgba_draws)
        {
            if (!same(draw.color, color) || !bounds.contains(draw.bounds.getlt()) || !bounds.contains(draw.bounds.getrb()))
                continue;
            l = std::min<int>(l, draw.bounds.l());
            t = std::min<int>(t, draw.bounds.t());
            r = std::max<int>(r, draw.bounds.r());
            b = std::max<int>(b, draw.bounds.b());
        }
        return l == bounds.l() && t == bounds.t() && r == bounds.r() && b == bounds.b();
    }

    // Id of the generated mask drawn over bounds in color, or 0.
    size_t mask_id(const Rectangle<int16_t>& bounds, const Color& color)
    {
        const auto& draws = test_support::rgba_draws;
        const auto found = std::find_if(draws.begin(), draws.end(), [&](const auto& draw) {
            return draw.bounds.contains(bounds.getlt()) && draw.bounds.contains(bounds.getrb()) &&
                same(draw.color, color);
        });
        return found == draws.end() ? size_t{0} : found->id;
    }

    bool text_drawn(const std::string& value)
    {
        const auto& text = test_support::drawn_text;
        return std::find(text.begin(), text.end(), value) != text.end();
    }

    void bind(Keyboard& keyboard, size_t slot, KeyType::Id type, int32_t action)
    {
        keyboard.assign(keyboard.get_quickslots()[slot], static_cast<uint8_t>(type), action);
    }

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

TEST_CASE("Action bar pages across 24 saved slots and wraps, one page hides the arrows")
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

TEST_CASE("Dropping a skill or item on a cell binds that quickslot, other drops do nothing")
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

TEST_CASE("Action bar draws a style panel per cell, key badges, and nothing when touch-first")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();
    bar.draw(1.0f);
    for (const auto& cell : layout.action_cells) CHECK(drawn(cell, UIStyle::HUD_FILL));
    CHECK(text_drawn(Keyboard::display_name(2)));
    CHECK_FALSE(drawn(layout.action_cells[0], UIStyle::shade(UIStyle::HUD_FILL, 0.06f)));

    test_support::rgba_draws.clear();
    test_support::drawn_text.clear();
    desktop(true);
    bar.update();
    bar.draw(1.0f);
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Action bar shows one page dot per page under the cells, the current one ORANGE, only when paged")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    const auto dots = [](const UnifiedHudLayout& layout) {
        std::vector<test_support::RgbaDraw> found;
        for (const auto& draw : test_support::rgba_draws)
            if (!same(draw.color, UIStyle::SHADOW) && draw.bounds.t() >= layout.action_cells.back().b() &&
                draw.bounds.b() <= layout.exp.t() &&
                draw.bounds.l() >= layout.action_cells[0].l() && draw.bounds.r() <= layout.action_cells.back().r())
                found.push_back(draw);
        return found;
    };
    for (const size_t count : {size_t{8}, size_t{12}})
    {
        REQUIRE(keyboard.set_quickslots(slots(count)));
        UIActionBar bar(keyboard, nullptr, {});
        test_support::rgba_draws.clear();
        bar.draw(1.0f);
        CHECK(dots(UnifiedHudLayout::current()).empty());
        CHECK_FALSE(bar.is_in_range(center(UnifiedHudLayout::current().action_prev)));
    }

    REQUIRE(keyboard.set_quickslots(slots(24)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();
    CHECK(bar.is_in_range(center(layout.action_prev)));
    test_support::rgba_draws.clear();
    bar.draw(1.0f);
    auto found = dots(layout);
    REQUIRE(found.size() == 2);
    CHECK(found[0].bounds.l() < found[1].bounds.l());
    CHECK_FALSE(found[0].bounds.overlaps(found[1].bounds));
    CHECK(same(found[0].color, UIStyle::ORANGE));
    CHECK_FALSE(same(found[1].color, UIStyle::ORANGE));

    test_support::cursor_press_id = 2;
    bar.send_cursor(true, center(layout.action_next));
    test_support::rgba_draws.clear();
    bar.draw(1.0f);
    found = dots(layout);
    REQUIRE(found.size() == 2);
    CHECK_FALSE(same(found[0].color, UIStyle::ORANGE));
    CHECK(same(found[1].color, UIStyle::ORANGE));
    // No page text floats above the bar any more.
    CHECK_FALSE(text_drawn("2/2"));

    desktop(true);
    bar.update();
    test_support::rgba_draws.clear();
    bar.draw(1.0f);
    CHECK(test_support::rgba_draws.empty());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Action bindings draw our glyphs on HUD_FILL, empty cells a plus, and skills their icon alone")
{
    using UIIcons::Glyph;
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    bind(keyboard, 0, KeyType::ACTION, KeyAction::ATTACK);
    bind(keyboard, 1, KeyType::ACTION, KeyAction::JUMP);
    bind(keyboard, 2, KeyType::ACTION, KeyAction::PICKUP);
    bind(keyboard, 3, KeyType::ACTION, KeyAction::NPCCHAT);
    bind(keyboard, 4, KeyType::MENU, KeyAction::INVENTORY);
    bind(keyboard, 5, KeyType::FACE, 100);
    bind(keyboard, 6, KeyType::SKILL, SKILL);
    UIActionBar bar(keyboard, nullptr, {});
    const auto& cells = UnifiedHudLayout::current().action_cells;
    bar.draw(1.0f);

    const std::pair<size_t, Glyph> expected[] = {{0, Glyph::SWORD}, {1, Glyph::JUMP}, {2, Glyph::PICKUP},
        {3, Glyph::TALK}, {4, Glyph::INVENTORY}, {5, Glyph::FACE}, {7, Glyph::PLUS}, {11, Glyph::PLUS}};
    for (const auto& entry : expected)
    {
        const auto cell = entry.first;
        const auto glyph = entry.second;
        CAPTURE(cell);
        CHECK(drawn(cells[cell], UIStyle::HUD_FILL));
        CHECK(test_support::drew_glyph(glyph, cells[cell]));
        if (glyph != Glyph::PLUS) CHECK_FALSE(test_support::drew_glyph(Glyph::PLUS, cells[cell]));
    }
    // A skill shows only its icon: no fill and no glyph behind it.
    CHECK_FALSE(drawn(cells[6], UIStyle::HUD_FILL));
    CHECK_FALSE(test_support::drew_glyph(Glyph::PLUS, cells[6]));
    // Every slot keeps its key chip.
    for (size_t cell = 0; cell < 12; ++cell) CHECK(text_drawn(Keyboard::display_name(static_cast<uint8_t>(cell + 2))));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Key chips sit on the cell's top-right corner, overlapping it, clear of the centre")
{
    test_support::HudFixture hud;
    for (const auto& [width, height] : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{568, 320}})
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, false, false);
        const auto layout = UnifiedHudLayout::current();
        for (const char* name : {"Q", "Ctrl", "PgDn"})
        {
            CAPTURE(name);
            const Text label(Text::A11B, Text::LEFT, Text::WHITE, name);
            const auto& cell = layout.action_cells[3];
            const auto chip = key_chip_bounds(cell, label);
            CHECK(chip.r() == cell.r() + 3);
            CHECK(chip.t() == cell.t() - 3);
            CHECK(chip.overlaps(cell));
            CHECK_FALSE(chip.contains(center(cell)));
            CHECK(chip.l() > cell.l());
            // It stays clear of the neighbouring cell's own chip.
            CHECK_FALSE(chip.overlaps(key_chip_bounds(layout.action_cells[4], label)));
        }
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Paging arrows are round chevron glyph buttons shown only with more than one page")
{
    using UIIcons::Glyph;
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(24)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();
    bar.draw(1.0f);
    CHECK(test_support::drew_glyph(Glyph::CHEVRON_LEFT, layout.action_prev));
    CHECK(test_support::drew_glyph(Glyph::CHEVRON_RIGHT, layout.action_next));
    CHECK_FALSE(test_support::drew_glyph(Glyph::CHEVRON_RIGHT, layout.action_prev));
    CHECK(std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
        return same(draw.color, UIStyle::SHADOW) && layout.action_prev.contains(draw.bounds.getlt()) &&
            layout.action_prev.contains(draw.bounds.getrb());
    }));

    REQUIRE(keyboard.set_quickslots(slots(12)));
    bar.update();
    test_support::rgba_draws.clear();
    bar.draw(1.0f);
    CHECK_FALSE(test_support::drew_glyph(Glyph::CHEVRON_LEFT, layout.action_prev));
    CHECK_FALSE(test_support::drew_glyph(Glyph::CHEVRON_RIGHT, layout.action_next));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Empty cells and unusable bindings do not activate")
{
    test_support::HudFixture hud;
    test_support::InventoryFixture items;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    bind(keyboard, 0, KeyType::ITEM, POTION);
    bind(keyboard, 1, KeyType::SKILL, SKILL);
    test_support::held_items = {{POTION, 0}};
    Inventory inventory;
    UIActionBar bar(keyboard, &inventory, {});
    const auto layout = UnifiedHudLayout::current();

    test_support::cursor_press_id = 2;
    bar.send_cursor(true, center(layout.action_cells[0]));
    test_support::cursor_press_id = 3;
    bar.send_cursor(true, center(layout.action_cells[5]));
    test_support::cursor_press_id = 4;
    CHECK(bar.send_cursor(true, center(layout.action_cells[5])).handled);
    CHECK(test_support::sent_actions.empty());

    test_support::held_items[POTION] = 3;
    test_support::cursor_press_id = 5;
    bar.send_cursor(true, center(layout.action_cells[0]));
    bar.send_cursor(true, center(layout.action_cells[0]));
    CHECK((test_support::sent_actions == std::vector<test_support::SentAction>{{KeyType::ITEM, POTION, true}}));
}

TEST_CASE("Action bar draws counts, cooldown sweeps with seconds, and a dim look for unusable cells")
{
    test_support::HudFixture hud;
    test_support::InventoryFixture items;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    bind(keyboard, 0, KeyType::ITEM, POTION);
    bind(keyboard, 1, KeyType::SKILL, SKILL);
    test_support::held_items = {{POTION, 0}};
    Inventory inventory;
    int32_t cooldown = 0;
    UIActionBar bar(keyboard, &inventory, [&](int32_t) { return cooldown; });
    const auto layout = UnifiedHudLayout::current();
    const auto& potion = layout.action_cells[0];
    const auto& skill = layout.action_cells[1];
    const auto draw = [&] {
        test_support::rgba_draws.clear();
        test_support::drawn_text.clear();
        bar.draw(1.0f);
    };

    draw();
    CHECK(text_drawn("0"));
    CHECK(drawn(potion, UIStyle::TRACK));
    CHECK_FALSE(drawn(skill, UIStyle::TRACK));
    CHECK(mask_id(skill, UIStyle::TRACK) == 0);

    cooldown = 20;
    bar.update();
    draw();
    const auto full = mask_id(skill, UIStyle::TRACK);
    CHECK(text_drawn("20"));
    cooldown = 12;
    bar.update();
    draw();
    const auto partial = mask_id(skill, UIStyle::TRACK);
    CHECK(text_drawn("12"));
    CHECK(full != 0);
    CHECK(partial != 0);
    CHECK(partial != full);

    cooldown = 0;
    bar.update();
    draw();
    CHECK(mask_id(skill, UIStyle::TRACK) == 0);
    CHECK_FALSE(text_drawn("12"));

    test_support::held_items[POTION] = 7;
    draw();
    CHECK(text_drawn("7"));
    CHECK_FALSE(drawn(potion, UIStyle::TRACK));
}

TEST_CASE("Hovering a cell highlights it and shows the binding tooltip, empty cells and leaving clear it")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    bind(keyboard, 0, KeyType::SKILL, SKILL);
    bind(keyboard, 1, KeyType::ITEM, POTION);
    bind(keyboard, 2, KeyType::ACTION, KeyAction::JUMP);
    Skillbook book;
    book.set_skill(SKILL, 7, 20, 0);
    UIActionBar bar(keyboard, nullptr, {}, &book);
    const auto layout = UnifiedHudLayout::current();
    using Tips = std::vector<std::string>;
    const std::string skill_tip = "skill:" + std::to_string(SKILL) + ":7";

    bar.send_cursor(false, center(layout.action_cells[0]));
    bar.send_cursor(false, center(layout.action_cells[0]));
    CHECK((test_support::tooltips == Tips{skill_tip}));
    bar.draw(1.0f);
    CHECK(drawn(layout.action_cells[0], UIStyle::shade(UIStyle::HUD_FILL, 0.06f)));
    CHECK_FALSE(drawn(layout.action_cells[1], UIStyle::shade(UIStyle::HUD_FILL, 0.06f)));

    test_support::tooltips.clear();
    bar.send_cursor(false, center(layout.action_cells[1]));
    CHECK((test_support::tooltips == Tips{"item:" + std::to_string(POTION)}));

    test_support::tooltips.clear();
    bar.send_cursor(false, center(layout.action_cells[2]));
    CHECK((test_support::tooltips == Tips{"clear"}));

    test_support::tooltips.clear();
    bar.send_cursor(false, center(layout.action_cells[9]));
    bar.send_cursor(false, {0, 0});
    CHECK((test_support::tooltips == Tips{"clear", "clear"}));

    test_support::tooltips.clear();
    bar.send_cursor(false, center(layout.action_cells[0]));
    bar.remove_cursor(false, {0, 0});
    CHECK((test_support::tooltips == Tips{skill_tip, "clear"}));

    desktop(true);
    bar.update();
    test_support::tooltips.clear();
    bar.send_cursor(false, center(layout.action_cells[1]));
    CHECK(test_support::tooltips.empty());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A pressed hotkey flashes only its bound cell, briefly")
{
    test_support::HudFixture hud;
    desktop();
    Keyboard keyboard;
    REQUIRE(keyboard.set_quickslots(slots(12)));
    UIActionBar bar(keyboard, nullptr, {});
    const auto layout = UnifiedHudLayout::current();
    const auto flashing = [&](size_t cell) {
        test_support::rgba_draws.clear();
        bar.draw(1.0f);
        return drawn(layout.action_cells[cell], FLASH);
    };

    CHECK_FALSE(flashing(0));
    bar.flash(2);
    CHECK(flashing(0));
    CHECK_FALSE(flashing(1));

    for (int tick = 0; tick < 100; ++tick) bar.update();
    CHECK_FALSE(flashing(0));

    bar.flash(250);
    CHECK_FALSE(flashing(0));

    desktop(true);
    bar.update();
    bar.flash(2);
    desktop();
    bar.update();
    CHECK_FALSE(flashing(0));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
