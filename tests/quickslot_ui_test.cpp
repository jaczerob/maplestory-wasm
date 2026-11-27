#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/IO/UI.h"
#include "client/IO/UITypes/UIQuickSlot.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/Geometry.h"
#include "client/Graphics/RgbaTexture.h"
#include "client/Audio/Audio.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <utility>
#include <vector>

namespace
{
    std::vector<std::vector<int8_t>> packets;
    std::vector<std::pair<std::string, jrc::Rectangle<int16_t>>> rendered_text;
    std::vector<jrc::Rectangle<int16_t>> shapes;
    uint64_t press_id = 0;

    jrc::Point<int16_t> center(const jrc::Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool drawn(const std::string& text)
    {
        return std::any_of(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) { return entry.first == text; });
    }

    class ProbeQuickSlot : public jrc::UIQuickSlot
    {
    public:
        using UIQuickSlot::UIQuickSlot;
        using UIQuickSlot::slot_bounds;

        bool click(jrc::Point<int16_t> at)
        {
            ++press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        void select_slot(int slot) { click(center(slot_bounds(slot))); }
        void press_button(uint16_t id) { click(center(buttons.at(id)->bounds(position))); }
        jrc::Rectangle<int16_t> panel_bounds() const { return get_bounds(); }
        jrc::Rectangle<int16_t> content_bounds() const { return content(); }
    };
}

namespace jrc
{
    UI::UI() : cursor_press_id(0), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return press_id; }
    Keyboard& UI::get_keyboard() { return keyboard; }
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool)
    {
        return {{}, {}, 0, 15, 0, 0};
    }
    void GraphicsGL::drawtext(const DrawArgument& args, const std::string& text, const Text::Layout& layout, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*)
    {
        rendered_text.emplace_back(text, Rectangle<int16_t>(args.getpos(), args.getpos() + Point<int16_t>(0, layout.height())));
    }
    void draw_rgba(size_t, int16_t, int16_t, const uint8_t*, const Rectangle<int16_t>& rect, const Color&)
    {
        shapes.push_back(rect);
    }
    void draw_solid(const Rectangle<int16_t>& rect, const Color&)
    {
        shapes.push_back(rect);
    }
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    void OutPacket::dispatch() { packets.push_back(data()); }
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0) {}
    ColorBox::ColorBox(int16_t width, int16_t height, Geometry::Color color, float opacity)
        : width(width), height(height), color(color), opacity(opacity) {}
    void ColorBox::draw(const DrawArgument&) const {}
}

TEST_CASE("quick slot editor captures keys, swaps duplicates, and applies changes")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Keyboard keyboard;
    ProbeQuickSlot editor(keyboard);
    packets.clear();

    editor.update();
    rendered_text.clear();
    shapes.clear();
    editor.draw(0.1f);
    CHECK(drawn("Quick Slots"));
    CHECK(drawn("Shift"));
    CHECK(drawn("PgUp"));
    for (const auto& label : {"Default", "Cancel", "OK"})
        CHECK(drawn(label));
    // The backdrop dims usable first; everything else stays on the panel.
    REQUIRE_FALSE(shapes.empty());
    CHECK(shapes.front() == Constants::usable_ui());
    for (size_t i = 1; i < shapes.size(); ++i)
    {
        CHECK(editor.panel_bounds().contains(shapes[i].getlt()));
        CHECK(editor.panel_bounds().contains(shapes[i].getrb()));
    }
    for (int slot = 0; slot < 12; ++slot)
    {
        CAPTURE(slot);
        const auto bounds = editor.slot_bounds(slot);
        CHECK(bounds.width() >= Constants::ui_pixels(44));
        CHECK(bounds.height() >= Constants::ui_pixels(44));
        CHECK(editor.content_bounds().contains(bounds.getlt()));
        CHECK(editor.content_bounds().contains(bounds.getrb()));
        CHECK(std::any_of(rendered_text.begin(), rendered_text.end(), [&](const auto& entry) {
            return bounds.contains(entry.second.getlt()) && bounds.contains(entry.second.getrb());
        }));
    }
    test_support::snapshot(test_support::artifact("quickslot-editor.ppm"), 800, 600);

    CHECK_FALSE(editor.assign_key(GLFW_KEY_Q));
    editor.select_slot(0);
    CHECK(editor.is_capturing());
    CHECK_FALSE(editor.assign_key(GLFW_KEY_LEFT));
    CHECK(editor.is_capturing());
    CHECK(editor.assign_key(GLFW_KEY_Q));
    CHECK_FALSE(editor.is_capturing());

    editor.select_slot(1);
    CHECK(editor.assign_key(GLFW_KEY_Q));
    editor.press_button(2);
    CHECK_FALSE(editor.is_active());

    CHECK(keyboard.get_quickslots()[0] == 82);
    CHECK(keyboard.get_quickslots()[1] == 16);
    REQUIRE(packets.size() == 1);
    CHECK(static_cast<uint8_t>(packets[0][0]) == 0xE1);
    CHECK(static_cast<uint8_t>(packets[0][2]) == 1);
    CHECK(static_cast<uint8_t>(packets[0][3]) == 12);
    CHECK(static_cast<uint8_t>(packets[0][4]) == 82);
    CHECK(static_cast<uint8_t>(packets[0][5]) == 16);
    CHECK(keyboard.get_quickslots_needs_save());
    ProbeQuickSlot retry(keyboard);
    retry.press_button(2);
    REQUIRE(packets.size() == 2);
    CHECK(packets[1] == packets[0]);
    CHECK(keyboard.get_quickslots_needs_save());
}

TEST_CASE("quick slot cancel discards staged keys and default applies only on OK")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Keyboard keyboard;
    Keyboard::Quickslots custom = Keyboard::DEFAULT_QUICKSLOTS;
    custom[0] = 16;
    keyboard.set_quickslots(custom);
    ProbeQuickSlot cancelled(keyboard);
    packets.clear();

    cancelled.select_slot(0);
    REQUIRE(cancelled.assign_key(GLFW_KEY_W));
    cancelled.press_button(1);
    CHECK_FALSE(cancelled.is_active());
    CHECK(keyboard.get_quickslots() == custom);
    CHECK(packets.empty());

    ProbeQuickSlot defaults(keyboard);
    defaults.select_slot(0);
    REQUIRE(defaults.assign_key(GLFW_KEY_W));
    defaults.press_button(0);
    CHECK(defaults.is_active());
    CHECK(packets.empty());
    defaults.press_button(2);
    CHECK(keyboard.get_quickslots() == Keyboard::DEFAULT_QUICKSLOTS);
    CHECK(packets.size() == 1);
}

TEST_CASE("quick slot editor discards staged keys on Escape or X and ignores drops and empty clicks")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Keyboard keyboard;
    const auto saved = keyboard.get_quickslots();
    packets.clear();

    ProbeQuickSlot escaped(keyboard);
    escaped.select_slot(0);
    REQUIRE(escaped.assign_key(GLFW_KEY_W));
    escaped.send_key(0, false, true);
    CHECK(escaped.is_active());
    escaped.send_key(0, true, true);
    CHECK_FALSE(escaped.is_active());
    escaped.press_button(2);
    CHECK(keyboard.get_quickslots() == saved);

    ProbeQuickSlot closed(keyboard);
    closed.select_slot(3);
    REQUIRE(closed.assign_key(GLFW_KEY_W));
    // Close is at the top right of the window card.
    const auto card = jrc::PanelFrame::compute(jrc::Constants::usable_ui(), jrc::Constants::ui_per_css(), false, false, jrc::Constants::touch_first()).card;
    const Point<int16_t> close_button(static_cast<int16_t>(card.r() - Constants::ui_pixels(26)),
        static_cast<int16_t>(card.t() + Constants::ui_pixels(26)));
    CHECK(closed.click(close_button));
    CHECK_FALSE(closed.is_active());
    CHECK(keyboard.get_quickslots() == saved);

    // Clicks between slots select nothing, and icon drops cannot bind keys here.
    ProbeQuickSlot editor(keyboard);
    const Point<int16_t> gap(static_cast<int16_t>(editor.slot_bounds(0).r() + 2), center(editor.slot_bounds(0)).y());
    CHECK_FALSE(editor.click(gap));
    CHECK_FALSE(editor.is_capturing());
    CHECK_FALSE(editor.assign_key(GLFW_KEY_W));
    editor.send_icon(Icon(), center(editor.slot_bounds(0)));
    editor.press_button(2);
    CHECK(packets.empty());
    CHECK(keyboard.get_quickslots() == saved);
}

TEST_CASE("quick slot defaults preserve saved slots beyond the editor")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Keyboard keyboard;
    Keyboard::Quickslots custom(24, 30);
    custom[0] = 16;
    std::fill(custom.begin() + 12, custom.end(), 99);
    keyboard.set_quickslots(custom);
    ProbeQuickSlot editor(keyboard);
    editor.press_button(0);
    editor.press_button(2);
    REQUIRE(keyboard.get_quickslots().size() == 24);
    CHECK(std::equal(keyboard.get_quickslots().begin() + 12, keyboard.get_quickslots().end(), custom.begin() + 12));
}

TEST_CASE("quick slot aliases right modifiers and labels Scroll Lock")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Keyboard keyboard;
    ProbeQuickSlot editor(keyboard);
    editor.select_slot(0);
    REQUIRE(editor.assign_key(GLFW_KEY_RIGHT_ALT));
    editor.press_button(2);
    CHECK(keyboard.get_quickslots()[0] == 56);

    Keyboard::Quickslots keys = keyboard.get_quickslots();
    keys[0] = 88;
    keyboard.set_quickslots(keys);
    ProbeQuickSlot scroll_lock(keyboard);
    rendered_text.clear();
    scroll_lock.draw(1.0f);
    CHECK(drawn("ScrLk"));
    test_support::draws.clear();
    scroll_lock.update();
    scroll_lock.draw(1.0f);
    test_support::snapshot(test_support::artifact("quickslot-scrolllock.ppm"), 800, 600);
}
