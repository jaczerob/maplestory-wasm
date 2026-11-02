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
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIStatusMessenger.h"
#include "client/IO/UITypes/UIStatusBar.h"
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
    class ProbeChatbar : public jrc::UIChatbar
    {
    public:
        using jrc::UIChatbar::UIChatbar;

        jrc::Rectangle<int16_t> arrow_bounds(const jrc::Texture& texture) const
        {
            const auto top_left = position - texture.get_origin();
            return {top_left, top_left + texture.get_dimensions()};
        }

        int16_t panel_right() const { return static_cast<int16_t>(position.x() - 10); }

    };

    struct TextDraw
    {
        std::string text;
        jrc::Point<int16_t> position;
        uint16_t maxwidth;
    };

    std::vector<TextDraw> text_draws;
    std::vector<jrc::Rectangle<int16_t>> rectangles;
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
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    Rectangle<int16_t> UIStatusbar::player_panel_bounds() const { return {}; }
    void OutPacket::dispatch() {}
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

TEST_CASE("Chat reflows background, transcript, field and hit region to its measured width")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    ProbeChatbar chat({512, 590});
    chat.update();
    chat.send_line(std::string(120, 'x'), UIChatbar::WHITE);
    chat.set_width(300);

    CHECK_FALSE(chat.is_in_range({201, 470}));
    CHECK(chat.is_in_range({202, 470}));
    CHECK(chat.send_cursor(false, {300, 540}).state == Cursor::CANCLICK);

    test_support::draws.clear();
    rectangles.clear();
    text_draws.clear();
    chat.draw(1.0f);
    CHECK(std::any_of(rectangles.begin(), rectangles.end(), [](const auto& rect) {
        return rect.width() == 300;
    }));
    auto transcript = std::find_if(text_draws.begin(), text_draws.end(), [](const auto& draw) {
        return draw.text == std::string(120, 'x');
    });
    REQUIRE(transcript != text_draws.end());
    CHECK(transcript->position.x() == 206);
    CHECK(transcript->maxwidth == 278);
    auto main = ui.root()["StatusBar2.img"]["mainBar"];
    const auto up_id = main["scrollUp"]["normal"]["0"].get_bitmap().id();
    const auto down_id = main["scrollDown"]["normal"]["0"].get_bitmap().id();
    const auto close_id = main["chatClose"]["normal"]["0"].get_bitmap().id();
    REQUIRE(up_id > 0);
    REQUIRE(down_id > 0);
    REQUIRE(close_id > 0);
    CHECK(std::none_of(test_support::draws.begin(), test_support::draws.end(), [up_id, down_id](const auto& draw) {
        return draw.bitmap.id() == up_id || draw.bitmap.id() == down_id;
    }));
    CHECK(std::any_of(test_support::draws.begin(), test_support::draws.end(), [close_id](const auto& draw) {
        return draw.bitmap.id() == close_id;
    }));
    const Texture scroll_up(main["scrollUp"]["normal"]["0"]);
    const Texture scroll_down(main["scrollDown"]["normal"]["0"]);
    for (const auto& arrow : {chat.arrow_bounds(scroll_up), chat.arrow_bounds(scroll_down)})
    {
        const jrc::Point<int16_t> point{static_cast<int16_t>(arrow.r() - 1),
            static_cast<int16_t>((arrow.t() + arrow.b()) / 2)};
        REQUIRE(point.x() > chat.panel_right());
        CHECK_FALSE(chat.is_in_range(point));
        const auto result = chat.send_cursor(false, point);
        CHECK(result.state == Cursor::IDLE);
        CHECK_FALSE(result.handled);
    }
    for (const char* name : {"chatEnter", "chatSpace2", "chatCover"})
    {
        const auto source = main[name].get_bitmap();
        auto artwork = std::find_if(test_support::draws.begin(), test_support::draws.end(),
            [source](const auto& draw) { return draw.bitmap.id() == source.id(); });
        REQUIRE(artwork != test_support::draws.end());
        CHECK(artwork->bounds.height() == source.height());
        CHECK(artwork->bounds.width() == (std::string(name) == "chatCover" ? source.width() : 300));
    }
    CHECK(chat.send_cursor(false, {210, 540}).state == Cursor::CANCLICK);

    chat.set_width(502);
    CHECK_FALSE(chat.is_in_range({-1, 470}));
    CHECK(chat.is_in_range({0, 470}));
    test_support::draws.clear();
    rectangles.clear();
    text_draws.clear();
    chat.draw(1.0f);
    CHECK(std::any_of(rectangles.begin(), rectangles.end(), [](const auto& rect) {
        return rect.width() == 502;
    }));
    transcript = std::find_if(text_draws.begin(), text_draws.end(), [](const auto& draw) {
        return draw.text == std::string(120, 'x');
    });
    REQUIRE(transcript != text_draws.end());
    CHECK(transcript->position.x() == 4);
    CHECK(transcript->maxwidth == 480);
}

TEST_CASE("Chat artwork stays inside its right edge beside the identity panel")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(800, 600);
    for (const int16_t width : {140, 300, 502})
    {
        ProbeChatbar chat({static_cast<int16_t>(width + 10), 590});
        chat.set_width(width);
        for (const bool open : {true, false})
        {
            INFO("width=" << width << ", open=" << open);
            test_support::draws.clear();
            chat.draw(1.0f);
            REQUIRE_FALSE(test_support::draws.empty());
            const auto space_id = ui.root()["StatusBar2.img"]["mainBar"][open ? "chatEnter" : "chatSpace"].get_bitmap().id();
            CHECK(std::any_of(test_support::draws.begin(), test_support::draws.end(), [space_id](const auto& draw) {
                return draw.bitmap.id() == space_id;
            }));
            for (const auto& draw : test_support::draws)
            {
                INFO("bitmap=" << draw.bitmap.id() << ", right=" << draw.bounds.r() << ", top=" << draw.bounds.t());
                CHECK(draw.bounds.r() <= chat.panel_right());
            }
            if (open)
            {
                const Texture close(ui.root()["StatusBar2.img"]["mainBar"]["chatClose"]["normal"]["0"]);
                const auto bounds = chat.arrow_bounds(close);
                const Point<int16_t> center{static_cast<int16_t>((bounds.l() + bounds.r()) / 2),
                    static_cast<int16_t>((bounds.t() + bounds.b()) / 2)};
                CHECK(chat.send_cursor(false, center).handled);
                CHECK(chat.send_cursor(true, center).handled);
                chat.send_cursor(false, center);
            }
        }
    }
}

TEST_CASE("Modern HUD chat artwork sits four pixels above the EXP track")
{
    using namespace jrc;
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    Constants::set_viewsize(1067, 720);

    UIHudLayout layout;
    layout.update(Constants::viewwidth(), Constants::viewheight(), 0);
    ProbeChatbar chat(layout.chat_position);
    chat.set_width(layout.chat_width);
    chat.update();
    test_support::draws.clear();
    chat.draw(1.0f);

    const size_t field_art_id = ui.root()["StatusBar2.img"]["mainBar"]["chatSpace2"].get_bitmap().id();
    const auto field_art = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [field_art_id](const auto& draw) { return draw.bitmap.id() == field_art_id; });
    REQUIRE(field_art != test_support::draws.end());
    CHECK(field_art->bounds.b() == layout.exp_top - 4);
    CHECK(layout.exp_top - field_art->bounds.b() == 4);
    const Point<int16_t> field_edge{static_cast<int16_t>(layout.chat_position.x() - 50),
        static_cast<int16_t>(layout.chat_position.y() - 35)};
    CHECK(chat.send_cursor(false, field_edge).state == Cursor::CANCLICK);
    CHECK(chat.send_cursor(false, {field_edge.x(), static_cast<int16_t>(field_edge.y() + 1)}).state == Cursor::IDLE);
}

TEST_CASE("Buff icons wrap inside the viewport and keep their cooldown cover aligned")
{
    using namespace jrc;
    test_support::NxFile skill("Skill.nx", nl::nx::skill);
    Constants::set_viewsize(120, 200);
    UIBuffList buffs;
    buffs.add_buff(1001004, 60'000);
    buffs.add_buff(2001002, 60'000);
    buffs.add_buff(3001004, 60'000);

    test_support::draws.clear();
    rectangles.clear();
    buffs.draw(1.0f);
    REQUIRE(test_support::draws.size() == 3);
    CHECK(std::all_of(test_support::draws.begin(), test_support::draws.end(), [](const auto& draw) {
        return draw.bounds.l() >= 0 && draw.bounds.t() >= 0 && draw.bounds.r() <= 120 && draw.bounds.b() <= 200;
    }));
    CHECK(std::any_of(test_support::draws.begin(), test_support::draws.end(), [](const auto& draw) {
        return draw.bounds.t() > 40;
    }));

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
