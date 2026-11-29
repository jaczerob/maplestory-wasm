#include "support/packet_fixture.h"
#include <doctest/doctest.h>

#include "client/Configuration.h"
#include "client/IO/Components/LoginLayout.h"
#include "client/Net/LoginChannels.h"
#include "client/Net/TypedLoginError.h"
#include "client/Net/Handlers/Helpers/LoginParser.h"

#include <cmath>
#include <vector>

namespace
{
    using namespace jrc;
    using Rect = Rectangle<int16_t>;

    std::vector<std::vector<int8_t>> sent;

    // Artwork sizes of Back/login.img/back/24, RaceSelect_new/Back0/1/0 and Title_new/MSTitle.
    constexpr Point<int16_t> SKY{630, 485}, ART{525, 495}, LOGO{397, 219};

    // A canvas of w x h UI pixels: UI y = 0 sits VIEWYOFFSET below its top, as in Constants::screen_ui.
    Rect screen(int16_t w, int16_t h) { return {0, w, -10, static_cast<int16_t>(h - 10)}; }
    Rect desktop(int16_t w, int16_t h) { return {0, w, 0, static_cast<int16_t>(h - 10)}; }

    LoginLayout compute(const Rect& canvas, const Rect& usable, bool error = false, bool link = false)
    {
        return LoginLayout::compute(canvas, usable, SKY, ART, LOGO, error, link);
    }

    bool inside(const Rect& outer, const Rect& inner)
    {
        return inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() && inner.b() <= outer.b();
    }

    // The shared expectations at every aspect ratio.
    void check_layout(const LoginLayout& layout, const Rect& canvas, const Rect& usable)
    {
        const double u = layout.unit;
        CHECK(layout.window.r() == usable.r() - std::lround(40 * u));
        CHECK(std::abs(layout.window.width() - 200 * u) <= 1);
        CHECK(inside(layout.sky, canvas));
        CHECK(layout.art.l() == canvas.l());
        CHECK(layout.art.r() < layout.window.l());
        CHECK(std::abs(layout.logo.width() - 170 * u) <= 1);
        CHECK(std::abs((layout.logo.l() + layout.logo.r()) - (layout.window.l() + layout.window.r())) <= 2);
        CHECK(layout.logo.b() < layout.window.t());
        CHECK(layout.logo.t() >= canvas.t());
        CHECK(inside(usable, layout.window));
        for (const Rect& row : {layout.account, layout.password, layout.remember, layout.submit})
            CHECK(inside(layout.window, row));
        CHECK(layout.header.t() == layout.window.t());
        CHECK(layout.account.t() > layout.header.b());
        CHECK(layout.password.t() > layout.account.b());
        CHECK(layout.remember.t() > layout.password.b());
        CHECK(layout.submit.t() > layout.remember.b());
        CHECK(layout.check.height() == layout.check.width());
    }

    test_support::PacketFixture server_entry(int8_t id, const std::vector<int32_t>& loads)
    {
        test_support::PacketFixture packet(0x0A);
        packet.write_byte(id);
        packet.write_string("Kitty");
        packet.write_byte(0);
        packet.write_string("");
        for (int8_t value : {100, 0, 100, 0, 0}) packet.write_byte(value);
        packet.write_byte(static_cast<int8_t>(loads.size()));
        for (size_t i = 0; i < loads.size(); ++i)
        {
            packet.write_string("Kitty-" + std::to_string(i + 1));
            packet.write_int(loads[i]);
            packet.write_byte(1);
            packet.write_byte(static_cast<int8_t>(i));
            packet.write_byte(0);
        }
        packet.write_short(0);
        return packet;
    }

    test_support::PacketFixture end_packet()
    {
        test_support::PacketFixture packet(0x0A);
        packet.write_byte(-1);
        return packet;
    }

    bool list(const test_support::PacketFixture& packet)
    {
        auto input = packet.input();
        const ServerListEntry entry = LoginParser::parse_server_entry(input);
        CHECK_FALSE(input.available()); // The whole v83 entry is read.
        return LoginChannels::get().list(entry);
    }

    void check_charlist_request(uint8_t channel)
    {
        REQUIRE(sent.size() == 1);
        CHECK(sent.front() == std::vector<int8_t>{0x05, 0x00, 0, 0, static_cast<int8_t>(channel)});
    }

    // Each case starts from a known saved channel and no channels or requests.
    void reset(uint8_t saved)
    {
        Setting<DefaultChannel>::get().save(saved);
        LoginChannels::get().clear();
        sent.clear();
    }
}

namespace jrc
{
    void OutPacket::dispatch() { sent.push_back(bytes); }
}

TEST_CASE("Login layout at the 640 x 360 unit minimum")
{
    const auto canvas = screen(640, 360), usable = desktop(640, 360);
    const auto layout = compute(canvas, usable);
    CHECK(layout.unit == 1.0);
    check_layout(layout, canvas, usable);
    CHECK(layout.window == Rect(400, 600, 110, 254));
    CHECK(layout.account == Rect(409, 591, 143, 167));
    CHECK(layout.submit == Rect(409, 591, 219, 245));
    // Art: 53 % of the width (339) is below 104 % of the height (374); its bottom hangs 4 % below the canvas.
    CHECK(layout.art.height() == 339);
    CHECK(layout.art.b() == 364);
}

TEST_CASE("Login layout on 4:3 caps the art by width")
{
    // 1024 x 768 CSS px lays out 800 x 600 UI px at 1.25 px per unit.
    const auto canvas = screen(800, 600), usable = desktop(800, 600);
    const auto layout = compute(canvas, usable);
    CHECK(layout.unit == 1.25);
    check_layout(layout, canvas, usable);
    CHECK(layout.art.height() == std::lround(0.53 * 800));
    CHECK(layout.art.r() < layout.window.l());
    CHECK(layout.window.width() == 250);
}

TEST_CASE("Login layout on 21:9 fills the height with art")
{
    // 3440 x 1440 CSS px lays out 1075 x 450 UI px.
    const auto canvas = screen(1075, 450), usable = desktop(1075, 450);
    const auto layout = compute(canvas, usable);
    CHECK(layout.unit == 1.25);
    check_layout(layout, canvas, usable);
    CHECK(layout.art.height() == std::lround(1.04 * 450));
    CHECK(layout.art.t() == canvas.t());
    // Extra width stays between the art and the window.
    CHECK(layout.window.l() - layout.art.r() > 200);
}

TEST_CASE("Login window keeps the safe-area inset and fits a phone")
{
    // 844 x 390 CSS px with 47 px side insets lays out 974 x 450 UI px; insets are 54 UI px.
    const auto canvas = screen(974, 450);
    const Rect usable(54, 920, -10, 440);
    const auto layout = compute(canvas, usable, true, true);
    check_layout(layout, canvas, usable);
    CHECK(layout.window.r() == 920 - 50);
}

TEST_CASE("Login error and link rows grow the window downwards")
{
    const auto canvas = screen(640, 360), usable = desktop(640, 360);
    const auto plain = compute(canvas, usable);
    const auto full = compute(canvas, usable, true, true);
    CHECK(plain.error.empty());
    CHECK(plain.link.empty());
    CHECK(full.window.t() == plain.window.t());
    CHECK(full.window.height() == plain.window.height() + 16 + 15);
    CHECK(full.error.t() > full.password.b());
    CHECK(full.error.b() < full.remember.t());
    CHECK(full.link.t() > full.submit.b());
    CHECK(inside(full.window, full.error));
    CHECK(inside(full.window, full.link));
    CHECK(inside(usable, full.window));
}

TEST_CASE("Login window keeps its place whatever usable's height")
{
    // 568 x 320 CSS px lays out 710 x 400 UI px; only usable's right edge pins the window.
    const auto canvas = screen(710, 400);
    const auto full = compute(canvas, desktop(710, 400), true, true);
    for (const Rect& usable : {Rect(0, 710, -10, 115), Rect(0, 710, -10, 40), Rect(0, 710, 100, 390)})
    {
        CAPTURE(usable.b());
        const auto layout = compute(canvas, usable, true, true);
        CHECK(layout.window == full.window);
        CHECK(layout.account == full.account);
        CHECK(layout.submit == full.submit);
        CHECK(layout.logo == full.logo);
    }
    CHECK(compute(canvas, Rect(0, 650, -10, 390)).window.r() == full.window.r() - 60);
}

TEST_CASE("Login layout without loaded artwork")
{
    const auto layout = LoginLayout::compute(screen(640, 360), desktop(640, 360), {}, {}, {}, false, false);
    CHECK(layout.sky.empty());
    CHECK(layout.art.empty());
    CHECK(layout.logo.empty());
    CHECK(layout.window == Rect(400, 600, 110, 254));
}

TEST_CASE("Channel choice keeps a saved channel in range")
{
    CHECK(LoginChannels::choose(0, 3) == 0);
    CHECK(LoginChannels::choose(2, 3) == 2);
    // Out of range, unset (0) and no channels fall back to channel 1.
    CHECK(LoginChannels::choose(3, 3) == 0);
    CHECK(LoginChannels::choose(255, 3) == 0);
    CHECK(LoginChannels::choose(0, 0) == 0);
    CHECK(LoginChannels::choose(1, 0) == 0);
}

TEST_CASE("Server list requests the saved channel")
{
    reset(1);
    CHECK(list(server_entry(0, {120, 40})));
    check_charlist_request(1);
    CHECK(LoginChannels::get().get_loads() == std::vector<int32_t>{120, 40});
    CHECK(LoginChannels::get().is_pending());
    CHECK(list(end_packet()));

    LoginChannels::get().received();
    CHECK(LoginChannels::get().get_selected() == 1);
    CHECK_FALSE(LoginChannels::get().is_pending());
    CHECK(Setting<DefaultChannel>::get().load() == 1);
}

TEST_CASE("Server list ignores the entry id byte")
{
    reset(0);
    CHECK(list(server_entry(3, {7})));
    check_charlist_request(0);
    CHECK(LoginChannels::get().get_loads() == std::vector<int32_t>{7});
    CHECK(list(end_packet()));
}

TEST_CASE("A saved channel out of range opens channel 1")
{
    reset(4);
    CHECK(list(server_entry(0, {1, 2})));
    check_charlist_request(0);
    LoginChannels::get().received();
    CHECK(Setting<DefaultChannel>::get().load() == 0);
}

TEST_CASE("Server list without usable channels reports at its end")
{
    SUBCASE("An entry without channels")
    {
        reset(0);
        CHECK(list(server_entry(0, {})));
        CHECK(sent.empty());
        CHECK(LoginChannels::get().get_loads().empty());
    }
    SUBCASE("No entry")
    {
        reset(0);
        CHECK(sent.empty());
    }
    CHECK_FALSE(LoginChannels::get().is_pending());
    CHECK_FALSE(list(end_packet()));
    CHECK_FALSE(LoginChannels::get().request(0));
    CHECK(sent.empty());
}

TEST_CASE("Channel switches wait for the character list in flight")
{
    reset(0);
    REQUIRE(list(server_entry(0, {10, 20, 30})));
    sent.clear();
    CHECK_FALSE(LoginChannels::get().request(2));
    CHECK(sent.empty());

    LoginChannels::get().received();
    CHECK_FALSE(LoginChannels::get().request(3));
    CHECK(sent.empty());
    CHECK(LoginChannels::get().request(2));
    check_charlist_request(2);
    // The switch is saved only once its character list arrives.
    CHECK(Setting<DefaultChannel>::get().load() == 0);
    CHECK(LoginChannels::get().get_selected() == 0);
    LoginChannels::get().received();
    CHECK(LoginChannels::get().get_selected() == 2);
    CHECK(Setting<DefaultChannel>::get().load() == 2);

    LoginChannels::get().clear();
    CHECK(LoginChannels::get().get_loads().empty());
    CHECK_FALSE(LoginChannels::get().request(0));
}

TEST_CASE("A refused channel frees the request and keeps the current channel")
{
    reset(0);
    // Nothing pending: a stray server status is not a refusal.
    CHECK_FALSE(LoginChannels::get().rejected());

    REQUIRE(list(server_entry(0, {10, 20})));
    LoginChannels::get().received();
    sent.clear();
    REQUIRE(LoginChannels::get().request(1));
    CHECK(LoginChannels::get().rejected());
    CHECK_FALSE(LoginChannels::get().is_pending());
    CHECK_FALSE(LoginChannels::get().rejected());
    // The refused channel is neither selected nor saved, and another request may follow.
    CHECK(LoginChannels::get().get_selected() == 0);
    CHECK(Setting<DefaultChannel>::get().load() == 0);
    sent.clear();
    CHECK(LoginChannels::get().request(1));
    check_charlist_request(1);
}

TEST_CASE("A retryable rate limit asks to try again; other refusals keep their message")
{
    using jrc::game::login_error_text;
    char throttled[] = "Too many sign-in attempts. Try again shortly.", denied[] = "Account admission was rejected", empty[] = "";
    kitty_game_v1_ProtocolError error{};
    error.code = kitty_game_v1_ErrorCode_ERROR_CODE_RATE_LIMITED;
    error.retryable = true;
    error.safe_message = throttled;
    CHECK(login_error_text(error) == "Too many attempts. Try again shortly.");
    error.safe_message = nullptr;
    CHECK(login_error_text(error) == "Too many attempts. Try again shortly.");

    // A rate limit the server does not mark retryable, and every other code, shows the server's message.
    error.retryable = false;
    error.safe_message = denied;
    CHECK(login_error_text(error) == denied);
    error.code = kitty_game_v1_ErrorCode_ERROR_CODE_UNAUTHENTICATED;
    CHECK(login_error_text(error) == denied);
    error.retryable = true;
    error.code = kitty_game_v1_ErrorCode_ERROR_CODE_UNAVAILABLE;
    CHECK(login_error_text(error) == denied);

    // A missing or empty message falls back to a generic refusal.
    for (char* message : {static_cast<char*>(nullptr), empty}) {
        error.safe_message = message;
        CHECK(login_error_text(error) == "The game service rejected the request.");
    }
}
