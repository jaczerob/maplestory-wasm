#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Configuration.h"
#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UILogin.h"
#include "client/IO/UITypes/UILoginNotice.h"
#include "client/IO/UITypes/UILoginWait.h"
#include "client/IO/UITypes/UISoftKey.h"
#include "client/IO/UITypes/UIWorldSelect.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <vector>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;

    class LoginView : public UILogin
    {
    public:
        Point<int16_t> location() const { return position; }
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
    };

    class WorldView : public UIWorldSelect
    {
    public:
        using UIWorldSelect::UIWorldSelect;
        Point<int16_t> location() const { return position; }
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool has_button(uint16_t id) const { return buttons.count(id) != 0; }
    };

    class NoticeView : public UILoginNotice
    {
    public:
        using UILoginNotice::UILoginNotice;
        Point<int16_t> location() const { return position; }
    };

    class WaitView : public UILoginwait
    {
    public:
        Point<int16_t> location() const { return position; }
    };

    class SoftKeyView : public UISoftkey
    {
    public:
        using UISoftkey::UISoftkey;
        Point<int16_t> location() const { return position; }
    };
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    void GraphicsGL::drawscreenfill(float, float, float, float alpha) { screen_fills.push_back(alpha); }
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    void GraphicsGL::draw(const nl::bitmap&, const Rectangle<int16_t>&, const Color&, float) {}
    void GraphicsGL::addbitmap(const nl::bitmap&) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}

    void OutPacket::dispatch() {}

    UI::UI() : cursor_press_id(1), enabled(true), quitted(false) {}
    void UI::disable() { enabled = false; }
    void UI::quit() { quitted = true; }
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}

    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}

    Music::Music(const std::string&) {}
    void Music::play() const {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
}

TEST_CASE("Login and world controls share the centered authored layout")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    Constants::set_viewsize(800, 600);
    LoginView login;
    CHECK(login.location() == Point<int16_t>(0, 0));
    const auto original_button = login.button_bounds(0);
    test_support::draws.clear();
    screen_fills.clear();
    login.draw(0.0f);
    CHECK(screen_fills == std::vector<float>{1.0f});
    const size_t password_art = ui.root()["Login.img"]["Title"]["PW"].get_bitmap().id();
    auto placeholder = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [password_art](const auto& draw) { return draw.bitmap.id() == password_art; });
    REQUIRE(placeholder != test_support::draws.end());
    const auto original_placeholder = placeholder->bounds;

    Constants::set_viewsize(1200, 800);
    login.update_screen(1200, 800);
    login.update();
    CHECK(login.location() == Point<int16_t>(200, 100));
    const auto moved_button = login.button_bounds(0);
    CHECK(moved_button.l() - original_button.l() == 200);
    CHECK(moved_button.t() - original_button.t() == 100);
    CHECK(login.send_cursor(true, {520, 355}).handled);
    CHECK_FALSE(login.send_cursor(true, {320, 255}).handled);
    screen_fills.clear();
    test_support::draws.clear();
    login.draw(1.0f);
    CHECK(screen_fills == std::vector<float>{1.0f});
    placeholder = std::find_if(test_support::draws.begin(), test_support::draws.end(),
        [password_art](const auto& draw) { return draw.bitmap.id() == password_art; });
    REQUIRE(placeholder != test_support::draws.end());
    CHECK(placeholder->bounds.l() - original_placeholder.l() == 200);
    CHECK(placeholder->bounds.t() - original_placeholder.t() == 100);

    World world{};
    world.channelcount = 2;
    WorldView selection({world}, 1);
    CHECK(selection.location() == Point<int16_t>(200, 100));
    const auto world_button = selection.button_bounds(0);
    CHECK(world_button.l() >= selection.location().x());
    selection.update_screen(1000, 700);
    CHECK(selection.location() == Point<int16_t>(100, 50));
    CHECK(selection.button_bounds(0).l() - world_button.l() == -100);
    screen_fills.clear();
    selection.draw(0.0f);
    CHECK(screen_fills == std::vector<float>{1.0f});

    WorldView empty({}, 0);
    CHECK_FALSE(empty.has_button(1));
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Login dialogs recenter on resize and keep a dragged location")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    using namespace jrc;

    Constants::set_viewsize(1200, 800);
    NoticeView notice(UILoginNotice::UNABLE_TO_CONNECT);
    CHECK(notice.location() == Point<int16_t>(419, 291));
    Constants::set_viewsize(1000, 700);
    notice.update_screen(1000, 700);
    CHECK(notice.location() == Point<int16_t>(319, 241));

    const auto drag_start = notice.location() + Point<int16_t>(5, 5);
    notice.send_cursor(true, drag_start);
    notice.send_cursor(false, drag_start + Point<int16_t>(40, 25));
    CHECK(notice.location() == Point<int16_t>(359, 266));
    Constants::set_viewsize(900, 650);
    notice.update_screen(900, 650);
    CHECK(notice.location() == Point<int16_t>(359, 266));

    Constants::set_viewsize(1200, 800);
    WaitView wait;
    CHECK(wait.location() == Point<int16_t>(459, 328));
    SoftKeyView softkey([](const std::string&) {});
    CHECK(softkey.location() == Point<int16_t>(530, 260));
    Constants::set_viewsize(1000, 700);
    wait.update_screen(1000, 700);
    softkey.update_screen(1000, 700);
    CHECK(wait.location() == Point<int16_t>(359, 278));
    CHECK(softkey.location() == Point<int16_t>(430, 210));
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Landscape login keeps fields and submit above the keyboard")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(0, 0, 568, 100, true, false);
    LoginView login;
    login.update();
    const auto account = login.location() + Point<int16_t>(320, 255);
    const auto password = login.location() + Point<int16_t>(320, 281);
    const auto submit = login.button_bounds(0);
    const auto area = Constants::usable_ui();
    CHECK(area.contains(account));
    CHECK(area.contains(password));
    CHECK(area.contains(submit.getlt()));
    CHECK(area.contains(submit.getrb()));
    CHECK(login.send_cursor(true, account).handled);
    CHECK(login.send_cursor(true, password).handled);
    CHECK_FALSE(login.send_cursor(true, {0, 0}).handled);

    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Compact channel rows keep separate tap targets")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(12, 0, 556, 320, true, false);
    World world{};
    world.channelcount = 10;
    WorldView selection({world}, 1);
    const auto first = selection.button_bounds(17);
    const auto sixth = selection.button_bounds(22);
    CHECK(Constants::usable_ui().contains(selection.button_bounds(1).getlt()));
    CHECK(Constants::usable_ui().contains(selection.button_bounds(0).getrb()));
    CHECK(first.height() >= Constants::ui_pixels(44));
    CHECK(sixth.t() > first.b());
    CHECK_FALSE(selection.send_cursor(false, {first.l(), static_cast<int16_t>(first.b() + 1)}).handled);
    CHECK(selection.send_cursor(true, sixth.getlt()).handled);
    CHECK(selection.get_channel_id() == 5);

    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
    selection.update_screen(800, 600);
    CHECK(selection.get_channel_id() == 5);
    CHECK(selection.button_bounds(17).height() < first.height());
}
