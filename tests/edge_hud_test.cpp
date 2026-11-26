#include "support/assets.h"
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

TEST_CASE("Chat opens on demand and keeps draft, channel, and history when reopened")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(0, 0, 568, 320, true, false);
    UnifiedHudLayout layout;
    layout.chat = {236, 320, 266, 310};
    layout.chat_tray = {12, 366, 90, 310};
    UIChatbar chat(Point<int16_t>{});
    chat.set_layout(layout);
    chat.update();
    chat.send_line("first line", UIChatbar::WHITE);
    chat.send_line("second line", UIChatbar::WHITE);

    const Point<int16_t> launcher{278, 288};
    const auto tap = [&](Point<int16_t> point) {
        ++chat_press_id;
        const auto result = chat.send_cursor(true, point);
        chat.send_cursor(false, point);
        return result.handled;
    };
    const auto draw_chat = [](const UIChatbar& bar) {
        text_draws.clear();
        test_support::draws.clear();
        bar.draw(1.0f);
    };
    const auto draw = [&] { draw_chat(chat); };
    const auto art_center = [&](size_t id) {
        const auto it = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [id](const auto& image) { return image.bitmap.id() == id; });
        REQUIRE(it != test_support::draws.end());
        CHECK(layout.chat_tray.contains(it->bounds.getlt()));
        CHECK(layout.chat_tray.contains(it->bounds.getrb()));
        return Point<int16_t>(it->bounds.get_horizontal().center(), it->bounds.get_vertical().center());
    };
    const auto has_text = [](const std::string& text) {
        return std::any_of(text_draws.begin(), text_draws.end(), [&](const auto& entry) { return entry.text == text; });
    };
    const auto main = ui.root()["StatusBar2.img"]["mainBar"];
    const auto field_art = main["chatSpace2"].get_bitmap().id();
    const auto all_art = main["chatTarget"]["all"].get_bitmap().id();
    const auto buddy_art = main["chatTarget"]["friend"].get_bitmap().id();
    const auto send_art = ui.root()["Basic.img"]["BtOK4"]["normal"]["0"].get_bitmap().id();

    CHECK_FALSE(chat.is_tray_open());
    CHECK_FALSE(tap({30, 160}));
    draw();
    CHECK(has_text("second line"));
    CHECK_FALSE(has_text("first line"));
    CHECK(tap(launcher));
    CHECK(chat.is_tray_open());
    CHECK_FALSE(focused_chat_field);
    chat.update();
    draw();
    CHECK(tap(art_center(all_art)));
    CHECK(tap(art_center(field_art)));
    REQUIRE(focused_chat_field);
    auto* field = focused_chat_field;
    field->apply_browser_edit(std::string(100, 'a'), 100);
    CHECK(field->get_text().size() == field->get_limit());
    field->apply_browser_edit("draft text", 10);
    CHECK(field->get_text() == "draft text");
    chat.send_scroll(1);

    layout.chat_tray = {16, 340, 24, 138};
    chat.set_layout(layout);
    chat.update();
    CHECK(focused_chat_field == field);
    draw();
    CHECK(field->get_text() == "draft text");
    CHECK(has_text("first line"));
    CHECK_FALSE(has_text("second line"));

    chat_dispatches = 0;
    chat.dismiss_tray();
    CHECK_FALSE(chat.is_tray_open());
    CHECK_FALSE(focused_chat_field);
    CHECK(field->get_state() == Textfield::DISABLED);
    chat.send_line("third line", UIChatbar::WHITE);
    CHECK_FALSE(tap({30, 80}));
    CHECK(chat_dispatches == 0);
    CHECK(tap(launcher));
    chat.update();
    draw();
    CHECK(field->get_text() == "draft text");
    CHECK(has_text("first line"));
    CHECK_FALSE(has_text("third line"));
    CHECK(layout.chat_tray.contains(art_center(buddy_art)));
    const auto send = art_center(send_art);
    CHECK(tap(send));
    CHECK(chat_dispatches == 1);
    CHECK(tap(send));
    CHECK(chat_dispatches == 1);
    chat.dismiss_tray();

    UIChatbar empty(Point<int16_t>{});
    empty.set_layout(layout);
    draw_chat(empty);
    CHECK(has_text("Chat"));
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Buff icons start beneath the status panel and keep their cooldown cover aligned")
{
    using namespace jrc;
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    Constants::set_viewsize(800, 600);
    const auto layout = UnifiedHudLayout::current();
    UIBuffList buffs;
    buffs.add_buff(1001004, 60'000);
    buffs.add_buff(2001002, 60'000);
    buffs.add_buff(3001004, 60'000);

    test_support::draws.clear();
    rectangles.clear();
    buffs.draw(1.0f);
    REQUIRE(test_support::draws.size() == 3);
    for (const auto& draw : test_support::draws)
    {
        CHECK(draw.bounds.t() == layout.buffs.t());
        CHECK(draw.bounds.l() >= layout.buffs.l());
        CHECK(draw.bounds.r() <= 800);
        CHECK_FALSE(draw.bounds.overlaps(layout.status));
        CHECK_FALSE(buffs.is_in_range(draw.bounds.getlt()));
    }

    BuffIcon cooldown(1001004, 8);
    cooldown.update();
    test_support::draws.clear();
    rectangles.clear();
    cooldown.draw({20, 30}, 1.0f);
    REQUIRE(test_support::draws.size() == 1);
    REQUIRE(rectangles.size() == 1);
    CHECK(test_support::draws[0].bounds.l() == 20);
    CHECK(test_support::draws[0].bounds.t() == 30);
    CHECK(rectangles[0].l() == 21);
    CHECK(rectangles[0].t() == 31);
    CHECK(rectangles[0].r() == 51);
    CHECK(rectangles[0].b() == 61);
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

    test_support::draws.clear();
    buffs.draw(1.0f);
    REQUIRE(test_support::draws.size() == 3);
    for (const auto& draw : test_support::draws)
    {
        for (const auto& button : layout.icon_buttons)
            CHECK_FALSE(draw.bounds.overlaps(button));
        CHECK_FALSE(draw.bounds.overlaps(layout.minimap));
        CHECK_FALSE(draw.bounds.overlaps(layout.quest));
        CHECK_FALSE(draw.bounds.overlaps(layout.notifications));
        CHECK_FALSE(draw.bounds.overlaps(layout.joystick));
        CHECK_FALSE(buffs.is_in_range(draw.bounds.getlt()));
    }
    Constants::set_viewsize(800, 600);
}
