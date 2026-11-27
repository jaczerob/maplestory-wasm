#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Character/Inventory/Inventory.h"
#include "client/Constants.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UITouchControls.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
    using namespace jrc;
    using ActionEvent = std::pair<KeyAction::Id, bool>;
    using Events = std::vector<ActionEvent>;
    using Sent = std::vector<test_support::SentAction>;
    using P = Point<int16_t>;

    constexpr int32_t RED_POTION = 2000000;
    constexpr int32_t SKILL = 1001004;

    void landscape(bool touch = true)
    {
        Constants::set_viewport_metrics(844, 390, 1);
        Constants::set_usable_ui(12, 0, 832, 390, touch, false);
    }

    P center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    Rectangle<int16_t> around(P point, int16_t radius)
    {
        return {static_cast<int16_t>(point.x() - radius), static_cast<int16_t>(point.x() + radius),
            static_cast<int16_t>(point.y() - radius), static_cast<int16_t>(point.y() + radius)};
    }

    bool same(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b() && a.a() == b.a();
    }

    // Joystick ring and knob colours, and the darker fill of a pressed button.
    const Color RING{0xFFFFFF40u};
    const Color KNOB{0xFFFFFF59u};
    const Color MOVING{0xFFFFFF8Cu};
    const Color PRESSED = UIStyle::shade(UIStyle::HUD_FILL, -0.10f);

    bool drawn(const Rectangle<int16_t>& bounds, const Color& color)
    {
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
            return draw.bounds == bounds && same(draw.color, color);
        });
    }

    bool drawn_inside(const Rectangle<int16_t>& area, const Color& color)
    {
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
            return area.contains(draw.bounds.getlt()) && area.contains(draw.bounds.getrb()) && same(draw.color, color);
        });
    }

    bool text_drawn(const std::string& value)
    {
        const auto& text = test_support::drawn_text;
        return std::find(text.begin(), text.end(), value) != text.end();
    }

    // Touch controls on the 844 x 390 landscape layout. With quickslots, keys 2..count+1 bind
    // a skill on quickslot 0, an HP potion on 1, and the Jump action on 2. The arc's first page shows
    // slots 0..3; the item row holds the potion followed by empty slots 3, 4, ...
    struct Touch
    {
        test_support::HudFixture hud;
        test_support::InventoryFixture items;
        Keyboard keyboard;
        Inventory inventory;
        UnifiedHudLayout layout;
        std::unique_ptr<UITouchControls> controls;
        Events events;
        int32_t cooldown = 0;
        bool accept = true;

        explicit Touch(size_t count = 0)
        {
            if (count > 0)
            {
                Keyboard::Quickslots keys;
                for (size_t i = 0; i < count; ++i) keys.push_back(static_cast<uint8_t>(i + 2));
                REQUIRE(keyboard.set_quickslots(keys));
                keyboard.assign(keys[0], static_cast<uint8_t>(KeyType::SKILL), SKILL);
                keyboard.assign(keys[1], static_cast<uint8_t>(KeyType::ITEM), RED_POTION);
                keyboard.assign(keys[2], static_cast<uint8_t>(KeyType::ACTION), KeyAction::JUMP);
                test_support::hp_potions = {RED_POTION};
                test_support::held_items = {{RED_POTION, 5}};
            }
            landscape();
            layout = UnifiedHudLayout::current();
            REQUIRE(layout.skill_count == 4);
            REQUIRE(layout.item_count == UnifiedHudLayout::ITEM_CELLS);
            controls = std::make_unique<UITouchControls>(keyboard, &inventory,
                [this](int32_t skill) { return skill == SKILL ? cooldown : 0; });
            controls->update(layout);
        }

        UITouchControls::Dispatch dispatch()
        {
            return [this](KeyAction::Id action, bool down) {
                events.emplace_back(action, down);
                return accept;
            };
        }

        bool touch(int id, TouchPhase phase, P position, bool can_talk = true)
        {
            return controls->handle_pointer(id, phase, position, layout, can_talk, dispatch(),
                [](KeyType::Id type, int32_t action, bool pressed) {
                    test_support::sent_actions.emplace_back(type, action, pressed);
                    return true;
                });
        }

        bool tap(int id, const Rectangle<int16_t>& area)
        {
            return touch(id, TouchPhase::Down, center(area)) && touch(id, TouchPhase::Up, center(area));
        }

        void draw(bool can_talk = true)
        {
            test_support::rgba_draws.clear();
            test_support::drawn_text.clear();
            controls->draw(layout, can_talk);
        }
    };
}

TEST_CASE("The joystick base floats under the thumb and slides release the old arrow first")
{
    Touch fixture;
    const auto& zone = fixture.layout.joystick;
    const auto middle = center(zone);
    const int16_t d = zone.width() / 4;

    // Off-center landing is neutral; returning to the zone center is then a move left.
    CHECK(fixture.touch(1, TouchPhase::Down, middle + P(zone.width() / 8, 0)));
    CHECK(fixture.controls->captures_pointer(1));
    CHECK(fixture.events.empty());
    CHECK(fixture.touch(1, TouchPhase::Move, middle));
    CHECK(fixture.controls->holds(KeyAction::LEFT));
    CHECK(fixture.touch(1, TouchPhase::Up, middle));

    fixture.events.clear();
    CHECK(fixture.touch(2, TouchPhase::Down, middle));
    for (const P offset : {P(d, 0), P(-d, 0), P(0, -d), P(0, d)})
        CHECK(fixture.touch(2, TouchPhase::Move, middle + offset));
    CHECK(fixture.controls->holds(KeyAction::DOWN));
    CHECK(fixture.touch(2, TouchPhase::Up, middle + P(0, d)));
    CHECK_FALSE(fixture.controls->captures_pointer(2));
    CHECK_FALSE(fixture.controls->holds(KeyAction::DOWN));
    CHECK((fixture.events == Events{{KeyAction::RIGHT, true}, {KeyAction::RIGHT, false},
        {KeyAction::LEFT, true}, {KeyAction::LEFT, false}, {KeyAction::UP, true}, {KeyAction::UP, false},
        {KeyAction::DOWN, true}, {KeyAction::DOWN, false}}));
}

TEST_CASE("Joystick diagonals keep the held axis until the other clearly leads")
{
    Touch fixture;
    const auto middle = center(fixture.layout.joystick);
    const int16_t d = fixture.layout.joystick.width() / 4;
    const auto move = [&](int16_t dx, int16_t dy) { return fixture.touch(1, TouchPhase::Move, middle + P(dx, dy)); };

    CHECK(fixture.touch(1, TouchPhase::Down, middle));
    CHECK(move(d, 0));
    CHECK(move(d, d * 11 / 10));
    CHECK(fixture.controls->holds(KeyAction::RIGHT));
    CHECK(move(d, d * 3 / 2));
    CHECK(fixture.controls->holds(KeyAction::DOWN));
    CHECK(move(d * 11 / 10, d));
    CHECK(fixture.controls->holds(KeyAction::DOWN));
    CHECK(move(d * 3 / 2, d));
    CHECK(fixture.controls->holds(KeyAction::RIGHT));
    CHECK(fixture.touch(1, TouchPhase::Cancel, {}));
    CHECK((fixture.events == Events{{KeyAction::RIGHT, true}, {KeyAction::RIGHT, false},
        {KeyAction::DOWN, true}, {KeyAction::DOWN, false}, {KeyAction::RIGHT, true}, {KeyAction::RIGHT, false}}));
}

TEST_CASE("The joystick dead zone is neutral, edges move at once, and the knob stays within reach")
{
    Touch fixture;
    const auto& zone = fixture.layout.joystick;
    const auto middle = center(zone);
    const int16_t reach = zone.width() / 3;

    CHECK(fixture.touch(1, TouchPhase::Down, middle));
    CHECK(fixture.touch(1, TouchPhase::Move, middle + P(reach / 4 - 2, 0)));
    CHECK(fixture.events.empty());

    // Dragging far outside the zone keeps moving with the knob clamped to its travel.
    CHECK(fixture.touch(1, TouchPhase::Move, {static_cast<int16_t>(zone.r() + 200), middle.y()}));
    CHECK(fixture.controls->holds(KeyAction::RIGHT));
    fixture.draw();
    CHECK(drawn(around(middle + P(reach, 0), zone.width() / 6), MOVING));
    CHECK(fixture.touch(1, TouchPhase::Move, middle));
    CHECK_FALSE(fixture.controls->holds(KeyAction::RIGHT));
    CHECK(fixture.touch(1, TouchPhase::Up, middle));

    fixture.draw();
    CHECK(drawn(around(middle, zone.width() / 6), KNOB));
    CHECK_FALSE(drawn_inside(zone, MOVING));

    CHECK(fixture.touch(2, TouchPhase::Down, {static_cast<int16_t>(zone.l() + 1), static_cast<int16_t>(zone.t() + 1)}));
    CHECK(fixture.touch(2, TouchPhase::Up, {}));
    CHECK((fixture.events == Events{{KeyAction::RIGHT, true}, {KeyAction::RIGHT, false},
        {KeyAction::LEFT, true}, {KeyAction::LEFT, false}}));
}

TEST_CASE("Other fingers press actions while one finger holds movement")
{
    Touch fixture;
    const auto& layout = fixture.layout;
    const auto middle = center(layout.joystick);
    const int16_t d = layout.joystick.width() / 4;

    CHECK(fixture.touch(1, TouchPhase::Down, middle));
    CHECK(fixture.touch(1, TouchPhase::Move, middle + P(d, 0)));
    CHECK(fixture.touch(2, TouchPhase::Down, center(layout.attack)));
    // A second finger in the joystick zone is captured but cannot steer.
    CHECK(fixture.touch(3, TouchPhase::Down, middle + P(-d, 0)));
    CHECK(fixture.touch(3, TouchPhase::Move, middle + P(0, -d)));
    CHECK(fixture.touch(2, TouchPhase::Move, center(layout.jump)));
    CHECK(fixture.touch(2, TouchPhase::Up, center(layout.jump)));
    CHECK(fixture.controls->holds(KeyAction::RIGHT));
    CHECK(fixture.touch(4, TouchPhase::Down, center(layout.jump)));
    // Sliding the movement finger onto a button keeps it on the joystick.
    CHECK(fixture.touch(1, TouchPhase::Move, center(layout.attack)));
    CHECK_FALSE(fixture.controls->holds(KeyAction::ATTACK));
    CHECK(fixture.touch(1, TouchPhase::Cancel, {}));
    CHECK(fixture.controls->holds(KeyAction::JUMP));
    CHECK(fixture.touch(3, TouchPhase::Move, middle + P(d, 0)));
    CHECK(fixture.touch(3, TouchPhase::Up, middle));
    CHECK(fixture.touch(4, TouchPhase::Up, center(layout.jump)));
    CHECK((fixture.events == Events{{KeyAction::RIGHT, true}, {KeyAction::ATTACK, true},
        {KeyAction::ATTACK, false}, {KeyAction::JUMP, true}, {KeyAction::RIGHT, false}, {KeyAction::JUMP, false}}));
}

TEST_CASE("Shared holds release once and release_all ends every capture")
{
    Touch fixture(12);
    const auto& layout = fixture.layout;
    const auto middle = center(layout.joystick);

    CHECK(fixture.touch(1, TouchPhase::Down, center(layout.attack)));
    CHECK(fixture.touch(2, TouchPhase::Down, center(layout.attack)));
    CHECK(fixture.touch(1, TouchPhase::Up, center(layout.attack)));
    CHECK(fixture.controls->holds(KeyAction::ATTACK));
    CHECK(fixture.touch(3, TouchPhase::Down, middle));
    CHECK(fixture.touch(3, TouchPhase::Move, middle + P(-layout.joystick.width() / 4, 0)));
    CHECK(fixture.touch(4, TouchPhase::Down, center(layout.skills[0])));
    fixture.controls->release_all(fixture.dispatch());
    for (int id : {2, 3, 4}) CHECK_FALSE(fixture.controls->captures_pointer(id));
    CHECK_FALSE(fixture.touch(2, TouchPhase::Cancel, {}));
    CHECK_FALSE(fixture.touch(4, TouchPhase::Up, center(layout.skills[0])));
    CHECK_FALSE(fixture.controls->holds(KeyAction::LEFT));
    CHECK_FALSE(fixture.controls->holds(KeyAction::ATTACK));
    fixture.controls->release_all(fixture.dispatch());
    CHECK(test_support::sent_actions.empty());
    CHECK((fixture.events == Events{{KeyAction::ATTACK, true}, {KeyAction::LEFT, true},
        {KeyAction::ATTACK, false}, {KeyAction::LEFT, false}}));
}

TEST_CASE("Rejected actions hold nothing and mouse-first play hides inert controls")
{
    Touch fixture(12);
    fixture.accept = false;
    CHECK(fixture.touch(1, TouchPhase::Down, center(fixture.layout.jump)));
    CHECK(fixture.controls->captures_pointer(1));
    CHECK_FALSE(fixture.controls->holds(KeyAction::JUMP));
    CHECK(fixture.touch(1, TouchPhase::Up, center(fixture.layout.jump)));
    CHECK((fixture.events == Events{{KeyAction::JUMP, true}}));

    fixture.accept = true;
    fixture.events.clear();
    landscape(false);
    const auto& layout = fixture.layout;
    for (const auto& area : {layout.joystick, layout.attack, layout.jump, layout.talk,
         layout.items[0], layout.page_button, layout.skills[0]})
    {
        CHECK_FALSE(fixture.touch(2, TouchPhase::Down, center(area)));
        CHECK_FALSE(fixture.touch(2, TouchPhase::Up, center(area)));
    }
    CHECK_FALSE(fixture.controls->captures_pointer(2));
    fixture.draw();
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
    CHECK(fixture.events.empty());
    CHECK(test_support::sent_actions.empty());
}

TEST_CASE("Talk is drawn and pressable only near an NPC, and no Pick Up button remains")
{
    Touch fixture;
    const auto& layout = fixture.layout;
    fixture.draw(false);
    CHECK_FALSE(drawn_inside(layout.talk, UIStyle::HUD_FILL));
    fixture.draw(true);
    CHECK(drawn(layout.talk, UIStyle::HUD_FILL));

    CHECK_FALSE(fixture.touch(1, TouchPhase::Down, center(layout.talk), false));
    CHECK(fixture.touch(1, TouchPhase::Down, center(layout.talk), true));
    CHECK(fixture.touch(1, TouchPhase::Up, center(layout.talk), false));
    CHECK((fixture.events == Events{{KeyAction::NPCCHAT, true}}));

    // Pick Up's old place, left of the item row, is playfield: it captures nothing and sends nothing.
    const P old_pickup(static_cast<int16_t>(layout.items[0].l() - Constants::ui_pixels(24)), center(layout.items[0]).y());
    CHECK_FALSE(fixture.touch(2, TouchPhase::Down, old_pickup, true));
    CHECK_FALSE(fixture.controls->captures_pointer(2));
    CHECK_FALSE(fixture.controls->holds(KeyAction::PICKUP));
    CHECK((fixture.events == Events{{KeyAction::NPCCHAT, true}}));
    CHECK(test_support::sent_actions.empty());
}

TEST_CASE("Pressed buttons shrink and darken until released")
{
    Touch fixture(12);
    const auto& attack = fixture.layout.attack;
    fixture.draw();
    CHECK(drawn(attack, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_inside(attack, PRESSED));

    CHECK(fixture.touch(1, TouchPhase::Down, center(attack)));
    CHECK(fixture.touch(2, TouchPhase::Down, center(fixture.layout.skills[0])));
    fixture.draw();
    CHECK_FALSE(drawn(attack, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn(attack, PRESSED));
    CHECK(drawn_inside(attack, PRESSED));
    CHECK_FALSE(drawn(fixture.layout.skills[0], UIStyle::HUD_FILL));

    CHECK(fixture.touch(1, TouchPhase::Up, center(attack)));
    CHECK(fixture.touch(2, TouchPhase::Cancel, {}));
    fixture.draw();
    CHECK(drawn(attack, UIStyle::HUD_FILL));
    CHECK_FALSE(drawn_inside(attack, PRESSED));
    CHECK(drawn(fixture.layout.skills[0], UIStyle::HUD_FILL));
}

TEST_CASE("Quickslot taps fire once on release while action bindings hold like buttons")
{
    Touch fixture(12);
    const auto skill = center(fixture.layout.skills[0]);
    CHECK(fixture.touch(1, TouchPhase::Down, skill));
    CHECK(fixture.controls->captures_pointer(1));
    CHECK(test_support::sent_actions.empty());
    CHECK(fixture.touch(1, TouchPhase::Move, skill + P(1, 1)));
    CHECK(fixture.touch(1, TouchPhase::Up, skill));
    CHECK_FALSE(fixture.controls->captures_pointer(1));
    CHECK((test_support::sent_actions == Sent{{KeyType::SKILL, SKILL, true}}));

    // The Jump binding presses on down and releases on up without a quickslot send.
    test_support::sent_actions.clear();
    const auto jump = center(fixture.layout.skills[2]);
    CHECK(fixture.touch(2, TouchPhase::Down, jump));
    CHECK(fixture.controls->holds(KeyAction::JUMP));
    CHECK(fixture.touch(2, TouchPhase::Up, jump));
    CHECK_FALSE(fixture.controls->holds(KeyAction::JUMP));
    CHECK((fixture.events == Events{{KeyAction::JUMP, true}, {KeyAction::JUMP, false}}));

    CHECK(fixture.tap(3, fixture.layout.items[0]));
    CHECK(fixture.tap(4, fixture.layout.items[0]));
    CHECK((test_support::sent_actions == Sent{{KeyType::ITEM, RED_POTION, true}, {KeyType::ITEM, RED_POTION, true}}));
}

TEST_CASE("Stale, cancelled, unusable, and empty quickslot taps fire nothing")
{
    Touch fixture(12);
    const auto skill = center(fixture.layout.skills[0]);

    CHECK(fixture.touch(1, TouchPhase::Down, skill));
    Constants::set_usable_ui(12, 0, 832, 390, true, false);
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
    fixture.keyboard.assign(fixture.keyboard.get_quickslots()[0], static_cast<uint8_t>(KeyType::SKILL), SKILL);
    fixture.controls->update(fixture.layout);

    fixture.cooldown = 3;
    CHECK(fixture.tap(5, fixture.layout.skills[0]));
    fixture.cooldown = 0;

    CHECK(fixture.tap(6, fixture.layout.skills[3]));

    test_support::held_items.clear();
    CHECK(fixture.tap(7, fixture.layout.items[0]));
    CHECK(fixture.tap(9, fixture.layout.items[1]));
    CHECK(test_support::sent_actions.empty());
    CHECK(fixture.events.empty());

    // The same binding fires again once nothing is stale.
    CHECK(fixture.tap(8, fixture.layout.skills[0]));
    CHECK((test_support::sent_actions == Sent{{KeyType::SKILL, SKILL, true}}));
}

TEST_CASE("The swap button pages all 12 quickslots four at a time, wraps, and voids pending taps")
{
    Touch paged(12);
    const auto& first = paged.layout.skills[0];
    const auto& swap = paged.layout.page_button;
    // The first cell fires the skill only on the first of three pages.
    const auto fires = [&](int id) {
        test_support::sent_actions.clear();
        CHECK(paged.tap(id, first));
        return test_support::sent_actions == Sent{{KeyType::SKILL, SKILL, true}};
    };
    CHECK(fires(1));
    CHECK(paged.tap(2, swap));
    CHECK_FALSE(fires(3));
    CHECK(paged.tap(4, swap));
    CHECK_FALSE(fires(5));
    CHECK(paged.tap(6, swap));
    CHECK(fires(7));

    // A held press turns one page on release; a cancelled one or a slide off the button turns none.
    CHECK(paged.touch(8, TouchPhase::Down, center(swap)));
    for (int step = 0; step < 5; ++step) CHECK(paged.touch(8, TouchPhase::Move, center(swap)));
    CHECK(fires(9));
    CHECK(paged.touch(8, TouchPhase::Up, center(swap)));
    CHECK_FALSE(fires(10));
    CHECK(paged.tap(11, swap));
    CHECK(paged.tap(12, swap));
    CHECK(fires(13));
    CHECK(paged.touch(14, TouchPhase::Down, center(swap)));
    CHECK(paged.touch(14, TouchPhase::Cancel, {}));
    CHECK(paged.touch(15, TouchPhase::Down, center(swap)));
    CHECK(paged.touch(15, TouchPhase::Move, center(paged.layout.jump)));
    CHECK(paged.touch(15, TouchPhase::Up, center(swap)));
    CHECK(fires(16));

    // A page turn by another finger while the skill is pressed shows a new binding: no fire.
    test_support::sent_actions.clear();
    CHECK(paged.touch(17, TouchPhase::Down, center(first)));
    CHECK(paged.tap(18, swap));
    CHECK(paged.touch(17, TouchPhase::Up, center(first)));
    CHECK(test_support::sent_actions.empty());

    // The dots above the button are not a target, and nothing turns from them.
    CHECK_FALSE(paged.touch(19, TouchPhase::Down, center(paged.layout.page_dots)));
    CHECK(paged.events.empty());
}

TEST_CASE("Quickslots draw cooldown sweeps with seconds and potion counts with a disabled look at zero")
{
    Touch fixture(12);
    const auto& skill = fixture.layout.skills[0];
    const auto& potion = fixture.layout.items[0];
    const auto sweep_id = [&]() {
        fixture.draw();
        const auto& draws = test_support::rgba_draws;
        const auto found = std::find_if(draws.begin(), draws.end(), [&](const auto& draw) {
            return draw.bounds == skill && same(draw.color, UIStyle::TRACK);
        });
        return found == draws.end() ? size_t{0} : found->id;
    };

    fixture.draw();
    CHECK(text_drawn("5"));
    CHECK_FALSE(drawn_inside(potion, UIStyle::TRACK));
    CHECK(sweep_id() == 0);

    fixture.cooldown = 20;
    fixture.controls->update(fixture.layout);
    const auto full = sweep_id();
    CHECK(text_drawn("20"));
    fixture.cooldown = 12;
    fixture.controls->update(fixture.layout);
    const auto partial = sweep_id();
    CHECK(text_drawn("12"));
    CHECK(full != 0);
    CHECK(partial != 0);
    CHECK(partial != full);

    fixture.cooldown = 0;
    fixture.controls->update(fixture.layout);
    CHECK(sweep_id() == 0);
    CHECK_FALSE(text_drawn("12"));

    test_support::held_items.clear();
    fixture.draw();
    CHECK(text_drawn("0"));
    CHECK(drawn_inside(potion, UIStyle::TRACK));
}

TEST_CASE("Dropping a skill on a touch quickslot binds it and drops elsewhere are refused")
{
    Touch fixture(12);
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
    CHECK_FALSE(fixture.controls->send_icon(icon, center(fixture.layout.page_button), fixture.layout));
    CHECK_FALSE(fixture.controls->send_icon(icon, {static_cast<int16_t>(fixture.layout.items[0].l() - 4),
        center(fixture.layout.items[0]).y()}, fixture.layout));
    CHECK_FALSE(fixture.controls->send_icon(icon, center(fixture.layout.attack), fixture.layout));
    // The item row takes items only: a skill dropped on its empty cell is refused, an item binds there.
    CHECK_FALSE(fixture.controls->send_icon(icon, center(fixture.layout.items[1]), fixture.layout));
    class DroppedItem : public Dropped
    {
    public:
        Keyboard::Mapping get_key_mapping() const override { return {KeyType::ITEM, RED_POTION + 1}; }
    };
    const Icon item(std::make_unique<DroppedItem>(), {}, -1);
    CHECK(fixture.controls->send_icon(item, center(fixture.layout.items[1]), fixture.layout));
    // skills[1] shows slot 1 (key 3); the item row's second cell is the empty slot 3 (key 5).
    CHECK((test_support::bound_quickslots == std::vector<std::pair<uint8_t, Keyboard::Mapping>>{
        {3, {KeyType::SKILL, SKILL + 2}}, {5, {KeyType::ITEM, RED_POTION + 1}}}));
}

TEST_CASE("Action buttons draw their glyphs and the swap button its dots, while hidden Talk draws none")
{
    using UIIcons::Glyph;
    Touch paged(12);
    const auto& layout = paged.layout;
    // The fill drawn inside the page button's hit box, or an empty rect.
    const auto fill_in_button = [&](const Color& color) {
        const auto& draws = test_support::rgba_draws;
        const auto found = std::find_if(draws.begin(), draws.end(), [&](const auto& draw) {
            return same(draw.color, color) && layout.page_button.contains(draw.bounds.getlt()) &&
                layout.page_button.contains(draw.bounds.getrb());
        });
        return found == draws.end() ? Rectangle<int16_t>{} : found->bounds;
    };
    paged.draw(true);
    CHECK(test_support::drew_glyph(Glyph::SWORD, layout.attack));
    CHECK(test_support::drew_glyph(Glyph::JUMP, layout.jump));
    CHECK(test_support::drew_glyph(Glyph::TALK, layout.talk));
    CHECK_FALSE(test_support::drew_glyph(Glyph::JUMP, layout.attack));
    // The swap button: a 25 HUD_FILL circle with the swap glyph, right-aligned with Jump, inside its hit box.
    const auto circle = fill_in_button(UIStyle::HUD_FILL);
    CHECK(circle.width() == Constants::ui_pixels(25));
    CHECK(circle.height() == Constants::ui_pixels(25));
    CHECK(circle.r() == layout.jump.r());
    CHECK(test_support::drew_glyph(Glyph::SWAP, circle));
    // Three dots, one orange for the current page, inside the strip above the button.
    const auto in_strip = [&](const Color& color) {
        return std::count_if(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
            return same(draw.color, color) && layout.page_dots.contains(draw.bounds.getlt()) &&
                layout.page_dots.contains(draw.bounds.getrb());
        });
    };
    CHECK(in_strip(UIStyle::ORANGE) == 1);
    CHECK(in_strip(Color(0xFFFFFFB3u)) == 2);

    // Pressing it shrinks and darkens the circle.
    CHECK(paged.touch(1, TouchPhase::Down, center(layout.page_button)));
    paged.draw(true);
    CHECK(fill_in_button(UIStyle::HUD_FILL).empty());
    CHECK(drawn_inside(circle, PRESSED));
    CHECK(paged.touch(1, TouchPhase::Cancel, {}));

    paged.draw(false);
    CHECK_FALSE(test_support::drew_glyph(Glyph::TALK, layout.talk));

    // The fewest quickslots a keyboard holds (eight) still make two pages: the button stays, with two dots.
    Touch fewest(8);
    fewest.draw(true);
    CHECK(test_support::drew_glyph(Glyph::SWAP, circle));
    CHECK(in_strip(UIStyle::ORANGE) == 1);
    CHECK(in_strip(Color(0xFFFFFFB3u)) == 1);
}

TEST_CASE("Page dots stay on screen when 24 quickslots make six pages")
{
    Touch many(24);
    many.draw(true);
    const auto& usable = Constants::usable_ui();
    const auto& strip = many.layout.page_dots;
    size_t dots = 0;
    for (const auto& draw : test_support::rgba_draws)
        if ((same(draw.color, UIStyle::ORANGE) || same(draw.color, Color(0xFFFFFFB3u))) &&
            draw.bounds.t() >= strip.t() && draw.bounds.b() <= strip.b())
        {
            ++dots;
            CHECK(draw.bounds.r() <= many.layout.page_dots.r());
            CHECK(usable.contains(draw.bounds.getlt()));
            CHECK(usable.contains(draw.bounds.getrb()));
        }
    CHECK(dots == 6);
}

TEST_CASE("Skill arc cells draw action glyphs without key chips, and empty cells are a faint fill with a small plus")
{
    using UIIcons::Glyph;
    // EMPTY_CELL: HUD_FILL at 60 % alpha.
    const Color faint{0x1B202A99u};
    // True when the 40 % plus glyph was drawn in cell.
    const auto small_plus = [](const Rectangle<int16_t>& cell) {
        const auto before = test_support::rgba_draws;
        UIIcons::draw_glyph_in(Glyph::PLUS, UIIcons::glyph_bounds(cell, 40));
        const auto expected = test_support::rgba_draws.back();
        test_support::rgba_draws = before;
        return std::any_of(before.begin(), before.end(), [&](const auto& draw) {
            return draw.id == expected.id && draw.bounds == expected.bounds;
        });
    };
    Touch fixture(12);
    const auto& layout = fixture.layout;
    // 25 potions: a count that is no key's display name.
    test_support::held_items[RED_POTION] = 25;
    fixture.draw();
    // The first page shows quickslots 0..3: the skill, the potion, the Jump action, then an empty slot.
    for (size_t cell = 0; cell < 3; ++cell)
    {
        CAPTURE(cell);
        CHECK(drawn(layout.skills[cell], UIStyle::HUD_FILL));
        CHECK_FALSE(small_plus(layout.skills[cell]));
    }
    CHECK(test_support::drew_glyph(Glyph::JUMP, layout.skills[2]));
    const auto& empty_cell = layout.skills[3];
    CHECK(small_plus(empty_cell));
    CHECK_FALSE(test_support::drew_glyph(Glyph::PLUS, empty_cell));
    CHECK(drawn(empty_cell, faint));
    CHECK_FALSE(drawn(empty_cell, UIStyle::HUD_FILL));
    // Key names mean nothing on a phone: no key chips on any cell.
    for (uint8_t key = 2; key < 14; ++key) CHECK_FALSE(text_drawn(Keyboard::display_name(key)));
    CHECK(std::none_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
        [](const auto& draw) { return same(draw.color, Color(0x1B202AE6u)); }));
    // The joystick is a faint ring with a translucent knob at rest; no solid base.
    CHECK(drawn_inside(layout.joystick, RING));
    CHECK(drawn_inside(layout.joystick, KNOB));
    CHECK_FALSE(drawn_inside(layout.joystick, UIStyle::HUD_FILL));

    // Item cells are rounded 38 squares inside larger hit boxes: the potion on HUD_FILL with its count, the rest
    // faint with a small plus.
    CHECK(drawn_inside(layout.item_faces[0], UIStyle::HUD_FILL));
    CHECK_FALSE(drawn(layout.items[0], UIStyle::HUD_FILL));
    CHECK(text_drawn("25"));
    for (size_t cell = 1; cell < layout.item_count; ++cell)
    {
        CAPTURE(cell);
        CHECK(layout.item_faces[cell].width() == Constants::ui_pixels(38));
        CHECK(small_plus(layout.item_faces[cell]));
        CHECK_FALSE(small_plus(layout.items[cell]));
        CHECK(drawn_inside(layout.item_faces[cell], faint));
        CHECK_FALSE(drawn(layout.items[cell], faint));
    }

    Touch empty;
    empty.draw();
    for (size_t cell = 0; cell < empty.layout.item_count; ++cell)
    {
        CHECK(small_plus(empty.layout.item_faces[cell]));
        CHECK(drawn_inside(empty.layout.item_faces[cell], faint));
    }
}

TEST_CASE("The item row shows item bindings first, then empty slots, while the arc pages every quickslot")
{
    Touch fixture(12);
    const auto& layout = fixture.layout;
    // Bind a second item on slot 7: it joins the row right after the potion, ahead of the empty slots.
    fixture.keyboard.assign(fixture.keyboard.get_quickslots()[7], static_cast<uint8_t>(KeyType::ITEM), RED_POTION + 1);
    test_support::held_items[RED_POTION + 1] = 2;
    fixture.controls->update(layout);
    CHECK(fixture.tap(1, layout.items[1]));
    CHECK(fixture.tap(2, layout.items[0]));
    CHECK((test_support::sent_actions == Sent{{KeyType::ITEM, RED_POTION + 1, true}, {KeyType::ITEM, RED_POTION, true}}));

    // The arc shows the items in their own places too: the potion on page 1, slot 7 last on page 2.
    test_support::sent_actions.clear();
    CHECK(fixture.tap(3, layout.skills[1]));
    CHECK(fixture.tap(4, layout.page_button));
    CHECK(fixture.tap(5, layout.skills[3]));
    CHECK(fixture.tap(6, layout.skills[0]));
    CHECK((test_support::sent_actions ==
        Sent{{KeyType::ITEM, RED_POTION, true}, {KeyType::ITEM, RED_POTION + 1, true}}));

    // Mouse-first play leaves the row inert.
    landscape(false);
    CHECK_FALSE(fixture.touch(4, TouchPhase::Down, center(layout.items[0])));
}
