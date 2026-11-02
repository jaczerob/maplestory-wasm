#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/IO/UI.h"
#include "client/IO/HudStyle.h"
#include "client/IO/UITypes/UIQuickSlot.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/Geometry.h"
#include "client/Audio/Audio.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <vector>

namespace
{
    std::vector<std::vector<int8_t>> packets;
    std::vector<std::string> rendered_text;
    std::vector<jrc::Rectangle<int16_t>> label_bounds;
    uint64_t press_id = 0;

    class ProbeQuickSlot : public jrc::UIQuickSlot
    {
    public:
        using UIQuickSlot::UIQuickSlot;

        void select_slot(int slot)
        {
            const int columns = jrc::hud_style() == jrc::HudStyle::MODERN ? 6 : 4;
            const int x = 64 + slot % columns * 35 + 15;
            const int y = 113 + slot / columns * 34 + 14;
            ++press_id;
            send_window_cursor(true, position + jrc::Point<int16_t>(x, y));
        }

        void press_button(uint16_t id) { button_pressed(id); }
        jrc::Rectangle<int16_t> panel_bounds() const
        {
            return {position, position + dimension};
        }
        jrc::Rectangle<int16_t> slot_bounds(int slot) const
        {
            const int columns = jrc::hud_style() == jrc::HudStyle::MODERN ? 6 : 4;
            const auto top_left = position + jrc::Point<int16_t>(64 + slot % columns * 35, 113 + slot / columns * 34);
            return {top_left, top_left + jrc::Point<int16_t>(30, 28)};
        }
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
        rendered_text.push_back(text);
        label_bounds.emplace_back(args.getpos(), args.getpos() + Point<int16_t>(0, layout.height()));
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
    set_hud_style(HudStyle::MODERN);
    Keyboard keyboard;
    ProbeQuickSlot editor(keyboard);
    packets.clear();

    test_support::draws.clear();
    rendered_text.clear();
    label_bounds.clear();
    editor.draw(0.1f);
    CHECK(std::find(rendered_text.begin(), rendered_text.end(), "Shift") != rendered_text.end());
    CHECK(std::find(rendered_text.begin(), rendered_text.end(), "PgUp") != rendered_text.end());
    const auto background_id = nl::nx::ui["UIWindow.img"]["KeyConfig"]["quickslotConfig"]["backgrnd"].get_bitmap().id();
    const auto background = nl::nx::ui["UIWindow.img"]["KeyConfig"]["quickslotConfig"]["backgrnd"].get_bitmap();
    int16_t background_right = 0;
    for (const auto& draw : test_support::draws)
        if (draw.bitmap.id() == background_id)
            background_right = std::max(background_right, draw.bounds.r());
    REQUIRE(background_right > 0);
    CHECK(background_right == editor.panel_bounds().r());
    CHECK(editor.panel_bounds().width() == background.width() + 2 * 35);
    CHECK(editor.slot_bounds(11).r() <= editor.panel_bounds().r());
    CHECK(editor.panel_bounds().width() >= editor.slot_bounds(11).r() - editor.panel_bounds().l() + 12);
    for (int slot = 0; slot < 12; ++slot)
    {
        const auto bounds = editor.slot_bounds(slot);
        CHECK(std::any_of(test_support::draws.begin(), test_support::draws.end(), [&](const auto& draw) {
            return draw.bitmap.id() == background_id && draw.bounds.contains(bounds.getlt()) &&
                draw.bounds.contains(bounds.getrb());
        }));
    }
    for (const auto& draw : test_support::draws)
        if (draw.bitmap.id() == background_id)
        {
            CHECK(draw.bounds.l() >= editor.panel_bounds().l());
            CHECK(draw.bounds.r() <= editor.panel_bounds().r());
            CHECK(draw.bounds.t() >= editor.panel_bounds().t());
            CHECK(draw.bounds.b() <= editor.panel_bounds().b());
        }
    for (int slot = 0; slot < 12; ++slot)
    {
        const auto bounds = editor.slot_bounds(slot);
        CHECK(bounds.l() >= editor.panel_bounds().l());
        CHECK(bounds.r() <= editor.panel_bounds().r());
        CHECK(bounds.t() >= editor.panel_bounds().t());
        CHECK(bounds.b() <= editor.panel_bounds().b());
    }
    REQUIRE(label_bounds.size() == 12);
    for (size_t slot = 0; slot < label_bounds.size(); ++slot)
    {
        CHECK(label_bounds[slot].t() >= editor.slot_bounds(slot).t());
        CHECK(label_bounds[slot].b() <= editor.slot_bounds(slot).b());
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
    CHECK(keyboard.get_quickslots() == custom);
    CHECK(packets.empty());

    ProbeQuickSlot defaults(keyboard);
    defaults.select_slot(0);
    REQUIRE(defaults.assign_key(GLFW_KEY_W));
    defaults.press_button(0);
    defaults.press_button(2);
    CHECK(keyboard.get_quickslots() == Keyboard::DEFAULT_QUICKSLOTS);
    CHECK(packets.size() == 1);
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

TEST_CASE("classic quick slot editor exposes eight slots and preserves the saved tail")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    set_hud_style(HudStyle::CLASSIC);
    Keyboard keyboard;
    Keyboard::Quickslots custom(24, 30);
    keyboard.set_quickslots(custom);
    ProbeQuickSlot editor(keyboard);
    rendered_text.clear();
    editor.draw(0.0f);
    CHECK(rendered_text.size() == 8);
    editor.select_slot(7);
    REQUIRE(editor.assign_key(GLFW_KEY_Q));
    editor.press_button(2);
    CHECK(keyboard.get_quickslots()[7] == 16);
    CHECK(std::all_of(keyboard.get_quickslots().begin() + 8, keyboard.get_quickslots().end(),
        [](uint8_t key) { return key == 30; }));
    set_hud_style(HudStyle::MODERN);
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
    CHECK(std::find(rendered_text.begin(), rendered_text.end(), "ScrLk") != rendered_text.end());
    test_support::draws.clear();
    scroll_lock.draw(1.0f);
    test_support::snapshot(test_support::artifact("quickslot-scrolllock.ppm"), 800, 600);
}
