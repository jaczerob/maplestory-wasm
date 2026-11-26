#include "support/assets.h"
#include "support/hud_doubles.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/Graphics/Geometry.h"
#include "client/IO/UI.h"
#include "client/IO/Components/ScrollingNotice.h"
#include "client/IO/UITypes/UIChatBar.h"
#include "client/IO/UITypes/UIBuffList.h"
#include "client/IO/UITypes/UIMiniMap.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIQuestTracker.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/Gameplay/Stage.h"
#include "client/Audio/Audio.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>

namespace
{
    struct TextDraw
    {
        std::string text;
        jrc::Point<int16_t> position;
        uint16_t maxwidth;
    };

    std::vector<TextDraw> text_draws;
    std::vector<jrc::Rectangle<int16_t>> rectangles;
    jrc::Textfield* focused_chat_field = nullptr;
    int chat_dispatches = 0;
    uint64_t chat_press_id = 1;
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    void GraphicsGL::drawrectangle(int16_t x, int16_t y, int16_t width, int16_t height, float, float, float, float)
    {
        rectangles.emplace_back(x, static_cast<int16_t>(x + width), y, static_cast<int16_t>(y + height));
    }

    Text::Layout::Layout() {}
    Text::Text(Font font, Alignment alignment, Color color, Background background,
        const std::string& value, uint16_t maxwidth, bool formatted)
        : font(font), alignment(alignment), color(color), background(background), maxwidth(maxwidth),
          formatted(formatted), text(value) {}
    Text::Text(Font font, Alignment alignment, Color color, const std::string& value,
        uint16_t maxwidth, bool formatted)
        : Text(font, alignment, color, NONE, value, maxwidth, formatted) {}
    Text::Text() : Text(A11M, LEFT, BLACK) {}
    int16_t Text::width() const
    {
        return static_cast<int16_t>(maxwidth ? std::min<size_t>(text.size() * 8, maxwidth) : text.size() * 8);
    }
    int16_t Text::height() const
    {
        return text.empty() ? 0 : static_cast<int16_t>(16 * std::max<size_t>(1,
            (text.size() * 8 + std::max<uint16_t>(1, maxwidth) - 1) / std::max<uint16_t>(1, maxwidth)));
    }
    uint16_t Text::advance(size_t position) const { return static_cast<uint16_t>(position * 8); }
    const std::string& Text::get_text() const { return text; }
    void Text::draw(const DrawArgument& args) const { text_draws.push_back({text, args.getpos(), maxwidth}); }
    void Text::draw_clipped(const DrawArgument& args, Range<int16_t>) const { draw(args); }
    void Text::change_text(const std::string& value) { text = value; }

    ColorBox::ColorBox(int16_t w, int16_t h, Geometry::Color c, float o)
        : width(w), height(h), color(c), opacity(o) {}
    ColorBox::ColorBox() : width(0), height(0), color(BLACK), opacity(0.0f) {}
    void ColorBox::setwidth(int16_t value) { width = value; }
    void ColorBox::setheight(int16_t value) { height = value; }
    void ColorBox::draw(const DrawArgument& args) const
    {
        const auto bounds = args.get_rectangle({}, {width, height});
        rectangles.push_back(bounds);
    }

    UI::UI()
        : state(std::make_unique<UIStateNull>()), cursor_press_id(1), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return chat_press_id; }
    void UI::focus_textfield(Textfield* field) { focused_chat_field = field; }
    void UI::blur_textfield(Textfield* field)
    {
        if (focused_chat_field == field) focused_chat_field = nullptr;
    }
    Rectangle<int16_t> UIMiniMap::get_bounds() const { return UIWindow::get_bounds(); }
    Rectangle<int16_t> UIQuestTracker::get_bounds() const { return UIWindow::get_bounds(); }
    void OutPacket::dispatch() { ++chat_dispatches; }
    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    bool AutoBattle::command(const std::string&) { return false; }
    Stage& Stage::get() { throw std::logic_error("unexpected stage access"); }
    bool Stage::toggle_autobattle() { return false; }
    void UIParty::clear_pending_party_invite() {}
    void UIStatusMessenger::show_party_invite(int32_t, const std::string&) {}
    void UIStatusMessenger::clear_party_invite() {}
}

TEST_CASE("Buff icons are 24 px squares in a row beneath the status panel, shaded as time runs out")
{
    using namespace jrc;
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    Constants::set_viewsize(800, 600);
    const auto layout = UnifiedHudLayout::current();
    UIBuffList buffs;
    buffs.add_buff(1001004, 60'000);
    buffs.add_buff(2001002, 60'000);
    buffs.add_buff(3001004, 60'000);

    // Icons load on the first update, never when the buff packet arrives.
    test_support::draws.clear();
    buffs.draw(1.0f);
    CHECK(test_support::draws.empty());
    buffs.update();
    test_support::draws.clear();
    buffs.draw(1.0f);
    REQUIRE(test_support::draws.size() == 3);
    for (const auto& draw : test_support::draws)
    {
        CHECK(draw.bounds.t() == layout.buffs.t());
        CHECK(draw.bounds.height() == Constants::ui_pixels(24));
        CHECK(draw.bounds.width() == Constants::ui_pixels(24));
        CHECK(draw.bounds.l() >= layout.buffs.l());
        CHECK(draw.bounds.r() <= 800);
        CHECK_FALSE(draw.bounds.overlaps(layout.status));
        CHECK_FALSE(buffs.is_in_range(draw.bounds.getlt()));
    }

    // A fresh buff is unshaded; one in its final seconds is fully shaded from the bottom.
    const Rectangle<int16_t> square(20, 44, 30, 54);
    BuffIcon fresh(1001004, 60'000);
    fresh.update();
    test_support::rgba_draws.clear();
    fresh.draw(square, 1.0f);
    CHECK(test_support::rgba_draws.empty());

    BuffIcon ending(1001004, 8);
    ending.update();
    test_support::draws.clear();
    test_support::rgba_draws.clear();
    ending.draw(square, 1.0f);
    REQUIRE(test_support::draws.size() == 1);
    CHECK(test_support::draws[0].bounds == square);
    REQUIRE_FALSE(test_support::rgba_draws.empty());
    CHECK(test_support::rgba_draws.front().bounds == square);
}

TEST_CASE("Touch buffs leave the HUD targets and notification slot available")
{
    using namespace jrc;
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(16, 0, 552, 320, true, false);
    const auto layout = UnifiedHudLayout::current();
    UIBuffList buffs;
    buffs.add_buff(1001004, 60'000);
    buffs.add_buff(2001002, 60'000);
    buffs.add_buff(3001004, 60'000);

    buffs.update();
    test_support::draws.clear();
    buffs.draw(1.0f);
    REQUIRE(test_support::draws.size() == 3);
    for (const auto& draw : test_support::draws)
    {
        for (const auto& button : layout.icon_buttons)
            CHECK_FALSE(draw.bounds.overlaps(button));
        CHECK_FALSE(draw.bounds.overlaps(layout.map_row));
        CHECK_FALSE(draw.bounds.overlaps(layout.party_button));
        CHECK_FALSE(draw.bounds.overlaps(layout.quest));
        CHECK_FALSE(draw.bounds.overlaps(layout.notifications));
        CHECK_FALSE(draw.bounds.overlaps(layout.joystick));
        CHECK_FALSE(buffs.is_in_range(draw.bounds.getlt()));
    }
    Constants::set_viewsize(800, 600);
}
