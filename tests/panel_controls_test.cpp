#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/IO/Components/PanelControls.h"
#include "client/IO/Components/UIStyle.h"

#include <algorithm>
#include <limits>

using namespace jrc;

namespace
{
    bool same_rgb(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b() && a.a() == b.a();
    }

    // Bounds of every draw in color; empty when nothing matches.
    Rectangle<int16_t> extent_of(const Color& color)
    {
        Rectangle<int16_t> found;
        bool any = false;
        for (const auto& draw : test_support::rgba_draws)
        {
            if (!same_rgb(draw.color, color)) continue;
            found = any ? Rectangle<int16_t>(std::min(found.l(), draw.bounds.l()), std::max(found.r(), draw.bounds.r()),
                std::min(found.t(), draw.bounds.t()), std::max(found.b(), draw.bounds.b())) : draw.bounds;
            any = true;
        }
        return found;
    }

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }
}

TEST_CASE("The stepper clamps to its range for every control, including at the int32 limits")
{
    test_support::HudFixture hud;
    Stepper stepper;
    CHECK(stepper.value() == 0);
    stepper.set_range(1, 25);
    CHECK(stepper.value() == 1);
    stepper.press(Stepper::MINUS);
    CHECK(stepper.value() == 1);
    stepper.press(Stepper::MINUS_TEN);
    CHECK(stepper.value() == 1);
    stepper.press(Stepper::PLUS);
    CHECK(stepper.value() == 2);
    stepper.press(Stepper::PLUS_TEN);
    CHECK(stepper.value() == 12);
    stepper.press(Stepper::PLUS_TEN);
    CHECK(stepper.value() == 22);
    stepper.press(Stepper::PLUS_TEN);
    CHECK(stepper.value() == 25);
    stepper.press(Stepper::PLUS);
    CHECK(stepper.value() == 25);
    stepper.press(Stepper::MINUS_TEN);
    CHECK(stepper.value() == 15);
    stepper.press(Stepper::MAX);
    CHECK(stepper.value() == 25);
    stepper.press(Stepper::NUM_CONTROLS);
    CHECK(stepper.value() == 25);

    stepper.set_value(-40);
    CHECK(stepper.value() == 1);
    stepper.set_value(400);
    CHECK(stepper.value() == 25);
    // Shrinking the range pulls the value in; an inverted range collapses to its minimum.
    stepper.set_range(1, 10);
    CHECK(stepper.value() == 10);
    stepper.set_range(5, 2);
    CHECK(stepper.value() == 5);
    stepper.press(Stepper::MAX);
    CHECK(stepper.value() == 5);

    constexpr auto top = std::numeric_limits<int32_t>::max(), bottom = std::numeric_limits<int32_t>::min();
    stepper.set_range(bottom, top);
    stepper.set_value(top - 3);
    stepper.press(Stepper::PLUS_TEN);
    CHECK(stepper.value() == top);
    stepper.set_value(bottom + 3);
    stepper.press(Stepper::MINUS_TEN);
    CHECK(stepper.value() == bottom);
}

TEST_CASE("Stepper controls line up around the value field and press by position")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(1280, 720, 1);
    Stepper stepper;
    stepper.set_range(1, 100);
    stepper.set_area({0, 400, 0, 44});
    std::vector<Rectangle<int16_t>> boxes;
    for (const auto control : {Stepper::MINUS_TEN, Stepper::MINUS, Stepper::PLUS, Stepper::PLUS_TEN, Stepper::MAX})
    {
        const auto box = stepper.control_bounds(control);
        CHECK(box.width() == 44);
        CHECK(box.height() == 44);
        boxes.push_back(box);
    }
    const auto field = stepper.value_bounds();
    CHECK(boxes[0].l() == 0);
    CHECK(boxes[1].r() < field.l());
    CHECK(field.r() < boxes[2].l());
    CHECK(boxes[2].r() < boxes[3].l());
    CHECK(boxes[3].r() < boxes[4].l());
    CHECK(boxes[4].r() == 400);

    CHECK(stepper.press_at(center(boxes[3])));
    CHECK(stepper.value() == 11);
    CHECK(stepper.press_at(center(boxes[4])));
    CHECK(stepper.value() == 100);
    CHECK_FALSE(stepper.press_at(center(field)));
    CHECK_FALSE(stepper.press_at({-5, 20}));
    CHECK(stepper.value() == 100);

    stepper.draw();
    CHECK(extent_of(UIStyle::DISABLED) == Rectangle<int16_t>(0, 400, 0, 44));
    // The white value field: its middle strip spans the field's full height.
    CHECK(std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& draw) {
        return draw.id == 0 && same_rgb(draw.color, UIStyle::CARD) && draw.bounds.t() == field.t() &&
            draw.bounds.b() == field.b() && draw.bounds.l() == field.l() + UIStyle::SLOT_RADIUS &&
            draw.bounds.r() == field.r() - UIStyle::SLOT_RADIUS;
    }));
    CHECK(std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), "100") !=
        test_support::drawn_text.end());

    // Too narrow for a field: nothing to press.
    stepper.set_area({0, 200, 0, 44});
    CHECK(stepper.control_bounds(Stepper::MAX).width() == 0);
    CHECK_FALSE(stepper.press_at({190, 20}));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Segmented controls split their track evenly and select only valid segments")
{
    test_support::HudFixture hud;
    SegmentedControl control({"Low", "Mid", "High"});
    control.set_area({0, 300, 0, 36});
    CHECK(control.segment_bounds(0) == Rectangle<int16_t>(0, 100, 0, 36));
    CHECK(control.segment_bounds(2) == Rectangle<int16_t>(200, 300, 0, 36));
    CHECK(control.segment_bounds(3).width() == 0);
    CHECK(control.segment_at({150, 18}) == 1);
    CHECK(control.segment_at({150, 50}) == -1);
    control.select(2);
    CHECK(control.selected() == 2);
    control.select(7);
    CHECK(control.selected() == 2);
    control.draw();
    CHECK(extent_of(UIStyle::NAV) == Rectangle<int16_t>(0, 300, 0, 36));
    CHECK(extent_of(UIStyle::ORANGE) == Rectangle<int16_t>(200, 300, 0, 36));
    CHECK((test_support::drawn_text == std::vector<std::string>{"Low", "Mid", "High"}));
}

TEST_CASE("Sections, slots, chips, and key chips draw their fills and labels in place")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(1280, 720, 1);
    draw_section({0, 300, 0, 36}, Text(Text::A12B, Text::LEFT, Text::WHITE, "Base"));
    CHECK(extent_of(UIStyle::SECTION) == Rectangle<int16_t>(0, 300, 0, 36));
    REQUIRE(test_support::text_positions.size() == 1);
    CHECK(test_support::text_positions[0].x() == Constants::ui_pixels(10));

    test_support::HudFixture::reset();
    const Rectangle<int16_t> slot(10, 54, 10, 54);
    draw_slot(slot, Texture(), Text(Text::A11B, Text::LEFT, Text::WHITE, "99"), false);
    CHECK(extent_of(UIStyle::SLOT) == slot);
    CHECK(extent_of(UIStyle::ORANGE).width() == 0);
    // The count is shadowed (two draws) and right-aligned near the slot's bottom right.
    REQUIRE(test_support::text_positions.size() == 2);
    CHECK(test_support::text_positions[1].x() + 12 <= slot.r());
    CHECK(test_support::text_positions[1].y() > slot.get_vertical().center());
    draw_slot(slot, Texture(), Text(), true);
    CHECK(extent_of(UIStyle::ORANGE) == slot);

    test_support::HudFixture::reset();
    const Text mesos(Text::A11B, Text::LEFT, Text::WHITE, "1,234");
    const auto width = chip_width(mesos, true);
    CHECK(width == 30 + 2 * Constants::ui_pixels(8) + Constants::ui_pixels(14) + Constants::ui_pixels(4));
    CHECK(chip_width(mesos, false) == 30 + 2 * Constants::ui_pixels(8));
    draw_chip({0, width, 0, 24}, mesos, UIIcons::Glyph::CASH_SHOP);
    CHECK(extent_of(Color(0xE1E1E1FFu)) == Rectangle<int16_t>(0, width, 0, 24));
    CHECK(extent_of(UIStyle::TEXT).width() == Constants::ui_pixels(14));
    draw_chip({0, width, 0, 24}, mesos, {}, true);
    CHECK(extent_of(Color(0x00000038u)) == Rectangle<int16_t>(0, width, 0, 24));

    // Key chips overhang the cell's corner by 3 px and grow with the label up to the cell's width.
    const Rectangle<int16_t> cell(100, 140, 100, 140);
    const Text key(Text::A11B, Text::LEFT, Text::WHITE, "Q");
    const auto right = key_chip_bounds(cell, key);
    CHECK(right.r() == cell.r() + 3);
    CHECK(right.t() == cell.t() - 3);
    // At least 14 CSS px, and tall enough for the label's glyphs when the UI scale shrinks CSS px.
    CHECK(right.height() == std::max<int>(Constants::ui_pixels(14), key.metrics().ascent + key.metrics().descent + 2));
    CHECK(right.width() >= Constants::ui_pixels(14));
    const auto left = key_chip_bounds(cell, key, true);
    CHECK(left.l() == cell.l() - 3);
    const Text long_key(Text::A11B, Text::LEFT, Text::WHITE, "PageDown");
    CHECK(key_chip_bounds(cell, long_key).width() == cell.width());
    CHECK(key_chip_bounds(cell, long_key).l() == cell.l() + 3);
    CHECK(key_chip_bounds(cell, long_key, true).r() == cell.r() - 3);
    CHECK(key_chip_bounds(cell, key).l() > cell.get_horizontal().center());
    test_support::HudFixture::reset();
    draw_key_chip(cell, key);
    CHECK(extent_of(Color(0x1B202AE6u)) == right);
    CHECK((test_support::drawn_text == std::vector<std::string>{"Q"}));

    // A chip on a cell at the canvas edges stays on the canvas.
    const auto canvas = Constants::screen_ui();
    const Rectangle<int16_t> corner(canvas.l(), static_cast<int16_t>(canvas.l() + 40), canvas.t(),
        static_cast<int16_t>(canvas.t() + 40));
    CHECK(key_chip_bounds(corner, key, true).t() == canvas.t());
    CHECK(key_chip_bounds(corner, key, true).l() == canvas.l());
    const Rectangle<int16_t> edge(static_cast<int16_t>(canvas.r() - 40), canvas.r(), canvas.t(),
        static_cast<int16_t>(canvas.t() + 40));
    CHECK(key_chip_bounds(edge, key).r() == canvas.r());
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
