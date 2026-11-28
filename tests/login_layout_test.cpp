#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Audio/Audio.h"
#include "client/Configuration.h"
#include "client/Constants.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/Components/TownBackdrop.h"
#include "client/IO/UITypes/UILogin.h"
#include "client/IO/UITypes/UILoginNotice.h"
#include "client/IO/UITypes/UILoginWait.h"
#include "client/IO/UITypes/UISoftKey.h"
#include "client/Net/OutPacket.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <vector>

namespace
{
    using namespace jrc;
    std::vector<float> screen_fills;
    uint64_t press_id = 1;

    class LoginView : public UILogin
    {
    public:
        const LoginLayout& rects() const { return layout; }
        const KeyboardBar& bar() const { return keyboard; }
        jrc::Rectangle<int16_t> account_bounds() const { return account.get_bounds(); }
        jrc::Rectangle<int16_t> password_bounds() const { return password.get_bounds(); }
        void focus_password()
        {
            account.set_state(Textfield::NORMAL);
            password.set_state(Textfield::FOCUSED);
        }
        Cursor::State hover(Point<int16_t> pin) { return send_cursor(false, pin).state; }
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool has_button(uint16_t id) const { return buttons.count(id) != 0; }
        Textfield::State account_state() const { return account.get_state(); }
        const std::string& account_text() const { return account.get_text(); }
        Textfield::State password_state() const { return password.get_state(); }

        bool press(Point<int16_t> pin)
        {
            ++press_id;
            const bool handled = send_cursor(true, pin).handled;
            send_cursor(false, pin);
            return handled;
        }
    };

    Point<int16_t> centre(const jrc::Rectangle<int16_t>& rect)
    {
        return {static_cast<int16_t>((rect.l() + rect.r()) / 2), static_cast<int16_t>((rect.t() + rect.b()) / 2)};
    }

    // Login button ids: Log in, Remember ID, Create account.
    constexpr uint16_t BT_LOGIN = 0, BT_REMEMBER = 1, BT_CREATE_ACCOUNT = 2;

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
    uint64_t UI::get_cursor_press_id() const { return press_id; }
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

TEST_CASE("Login draws its art into the unit layout")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    for (const auto& size : {std::pair{640, 360}, std::pair{800, 600}, std::pair{1075, 450}})
    {
        const int width = size.first, height = size.second;
        CAPTURE(width);
        Constants::set_viewsize(width, height);
        LoginView login;
        login.update();
        const auto& layout = login.rects();
        CHECK(layout.unit == doctest::Approx(std::min(width / 640.0, height / 360.0)));
        test_support::draws.clear();
        screen_fills.clear();
        login.draw(1.0f);
        CHECK(screen_fills == std::vector<float>{1.0f});

        const auto bounds_of = [](nl::node art) {
            const auto id = art.get_bitmap().id();
            auto draw = std::find_if(test_support::draws.begin(), test_support::draws.end(),
                [id](const auto& entry) { return entry.bitmap.id() == id; });
            REQUIRE(draw != test_support::draws.end());
            return draw->bounds;
        };
        const nl::node login_img = ui.root()["Login.img"];
        CHECK(bounds_of(map.root()["Back"]["login.img"]["back"]["24"]) == layout.sky);
        CHECK(bounds_of(login_img["RaceSelect_new"]["Back0"]["1"]["0"]) == layout.art);
        CHECK(bounds_of(login_img["Title_new"]["MSTitle"]) == layout.logo);
        CHECK_FALSE(layout.sky.empty());
        CHECK(layout.art.r() < layout.window.l());
        CHECK(login.button_bounds(BT_LOGIN) == layout.submit);
        // Only the web build reads a website address, so the native screen has no link.
        CHECK_FALSE(login.has_button(BT_CREATE_ACCOUNT));
        CHECK(layout.link.empty());
    }
    Constants::set_viewsize(800, 600);
}

TEST_CASE("Each login screen picks a character select town other than the last one")
{
    using namespace jrc;
    Setting<LastTown>::get().save(255);
    size_t previous = TownBackdrop::TOWNS.size();
    for (int i = 0; i < 20; ++i)
    {
        LoginView login;
        const size_t town = TownBackdrop::visit_town();
        CHECK(town < TownBackdrop::TOWNS.size());
        CHECK(town != previous);
        CHECK(Setting<LastTown>::get().load() == town);
        // Updates stream the town without picking another.
        login.update();
        CHECK(TownBackdrop::visit_town() == town);
        previous = town;
    }
}

TEST_CASE("Login fields take presses anywhere in their wells")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    Setting<SaveLogin>::get().save(false);
    Constants::set_viewsize(800, 600);
    LoginView login;
    login.update();
    const auto& layout = login.rects();
    CHECK(login.account_state() == Textfield::FOCUSED);
    CHECK(login.press({static_cast<int16_t>(layout.password.r() - 2), static_cast<int16_t>(layout.password.b() - 2)}));
    CHECK(login.password_state() == Textfield::FOCUSED);
    CHECK(login.account_state() == Textfield::NORMAL);
    CHECK(login.press(layout.account.getlt()));
    CHECK(login.account_state() == Textfield::FOCUSED);
    // Outside the window nothing answers, and the focused field lets go.
    CHECK_FALSE(login.press({5, 5}));
    CHECK(login.account_state() == Textfield::NORMAL);
}

TEST_CASE("Remember ID round-trips through the saved settings")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    Constants::set_viewsize(800, 600);
    Setting<SaveLogin>::get().save(false);
    Setting<DefaultAccount>::get().save("RememberedHero");
    {
        LoginView login;
        CHECK(login.account_text().empty());
        CHECK(login.press(centre(login.button_bounds(BT_REMEMBER))));
        CHECK(Setting<SaveLogin>::get().load());
        // The box and its label are the target; the rest of the row is not.
        const auto target = login.button_bounds(BT_REMEMBER);
        CHECK(target.l() == login.rects().check.l());
        CHECK(target.r() < login.rects().remember.r());
    }
    {
        LoginView login;
        CHECK(login.account_text() == "RememberedHero");
        CHECK(login.password_state() == Textfield::FOCUSED);
        CHECK(login.press(centre(login.rects().check)));
        CHECK_FALSE(Setting<SaveLogin>::get().load());
    }
    LoginView forgotten;
    CHECK(forgotten.account_text().empty());
}

TEST_CASE("Login failures show inline under the fields")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    // Banned, wrong password, unknown ID, already logged in, and the server-side failures.
    for (int32_t reason : {2, 3, 4, 5, 7, 6, 8, 9, 10, 16})
    {
        CAPTURE(reason);
        CHECK_FALSE(UILogin::failure_text(reason).empty());
    }
    CHECK(UILogin::failure_text(4) == "Incorrect password.");
    CHECK(UILogin::failure_text(16) == UILogin::SERVER_UNAVAILABLE);
    // Success, terms of service, wrong gateway and unknown reasons keep their notices.
    for (int32_t reason : {0, 1, 14, 23, 99, -1})
    {
        CAPTURE(reason);
        CHECK(UILogin::failure_text(reason).empty());
    }

    Constants::set_viewsize(640, 360);
    LoginView login;
    const auto plain = login.rects();
    login.show_error(UILogin::failure_text(5));
    const auto shown = login.rects();
    CHECK(plain.error.empty());
    CHECK_FALSE(shown.error.empty());
    CHECK(shown.error.t() > shown.password.b());
    CHECK(shown.submit.t() > plain.submit.t());
    CHECK(login.button_bounds(BT_LOGIN) == shown.submit);
    login.show_error({});
    CHECK(login.rects().window == plain.window);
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

TEST_CASE("Landscape login docks the focused field and Log in above the keyboard")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    test_support::NxFile map("Map.nx", nl::nx::map);
    using namespace jrc;

    // 844 x 390 CSS px with 47 px side insets and a 21 px home indicator.
    Setting<SaveLogin>::get().save(false);
    Constants::set_viewport_metrics(844, 390, 1);
    Constants::set_usable_ui(47, 0, 797, 369, true, false);
    LoginView login;
    login.update();
    const LoginLayout resting = login.rects();
    const auto relayout = [&](double bottom, bool editor) {
        Constants::set_usable_ui(47, 0, 797, bottom, true, false, editor);
        login.update_screen(Constants::viewwidth(), Constants::viewheight());
        login.update();
    };
    const auto check_resting = [&]() {
        CHECK_FALSE(login.bar().shown());
        CHECK(login.rects().window == resting.window);
        CHECK(login.account_bounds() == resting.account);
        CHECK(login.password_bounds() == resting.password);
        CHECK(login.button_bounds(BT_LOGIN) == resting.submit);
    };
    check_resting();

    // An editor that leaves the whole area, such as a hardware keyboard, shows no bar.
    relayout(369, true);
    check_resting();

    // The keyboard covers 60 % of the height: the window stays and the ID and Log in dock above it.
    relayout(156, true);
    const auto usable = Constants::usable_ui();
    const KeyboardBar bar = login.bar();
    REQUIRE(bar.shown());
    CHECK(login.rects().window == resting.window);
    CHECK(login.rects().account == resting.account);
    CHECK(login.account_bounds() == bar.field);
    CHECK(login.password_bounds() == resting.password);
    CHECK(login.button_bounds(BT_LOGIN) == bar.button);
    for (const auto& rect : {bar.field, bar.button})
    {
        CHECK(usable.contains(rect.getlt()));
        CHECK(usable.contains(rect.getrb()));
    }
    CHECK(bar.error.empty());
    login.draw(1.0f);

    // The dimmed window takes no presses; Log in in the bar does.
    CHECK(login.press(centre(login.button_bounds(BT_REMEMBER))));
    CHECK_FALSE(Setting<SaveLogin>::get().load());
    CHECK(login.hover(centre(resting.submit)) == Cursor::IDLE);
    CHECK(login.hover(centre(bar.button)) == Cursor::CANCLICK);

    // Focus moving to the password docks it instead.
    login.focus_password();
    login.update();
    CHECK(login.password_bounds() == bar.field);
    CHECK(login.account_bounds() == resting.account);

    // A failure shows in the bar above the field, which stays above the keyboard.
    login.show_error(UILogin::failure_text(4));
    CHECK_FALSE(login.bar().error.empty());
    CHECK(login.bar().error.b() < login.bar().field.t());
    CHECK(usable.contains(login.bar().error.getlt()));
    CHECK(login.bar().field == bar.field);
    CHECK(login.password_bounds() == login.bar().field);
    login.show_error({});

    // Closing the keyboard restores the screen unchanged.
    relayout(369, false);
    check_resting();

    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
}
