#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Audio/Audio.h"
#include "client/Constants.h"
#include "client/Gameplay/EventClock.h"
#include "client/Gameplay/MapleMap/MapWeather.h"
#include "client/IO/Components/UIStyle.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>

using namespace jrc;

namespace
{
    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture() { Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT); }
    };

    template<typename T>
    void run(T& presenter, int milliseconds)
    {
        for (int elapsed = 0; elapsed < milliseconds; elapsed += Constants::TIMESTEP) presenter.update();
    }

    bool drew_pill()
    {
        const auto fill = UIStyle::HUD_STRONG;
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& d) {
            return d.color.r() == fill.r() && d.color.g() == fill.g() && d.color.b() == fill.b() && d.color.a() == fill.a();
        });
    }

    void draw(const EventClock& clock)
    {
        test_support::HudFixture::reset();
        clock.draw();
    }

    std::vector<Texture> valid_frames(size_t count) { return std::vector<Texture>(count, Texture(nl::node())); }

    bool on_screen(const MapWeather& weather, double margin)
    {
        const auto screen = Constants::screen_ui();
        return std::all_of(weather.get_flakes().begin(), weather.get_flakes().end(), [&](const MapWeather::Flake& f) {
            return f.x >= screen.l() - margin && f.x <= screen.r() + margin && f.y >= screen.t() - margin &&
                f.y <= screen.b() + margin;
        });
    }
}

TEST_CASE("Music names map to their Sound paths")
{
    CHECK(bgm_path("Bgm09/TimeAttack") == "Bgm09.img/TimeAttack");
    CHECK(bgm_path("Bgm14/Ariant") == "Bgm14.img/Ariant");
    CHECK(bgm_path("Bgm09/Sub/Track") == "Bgm09.img/Sub/Track");
}

TEST_CASE("Malformed music names have no Sound path")
{
    for (const char* name : {"", "TimeAttack", "/TimeAttack", "Bgm09/", "/"})
        CHECK_MESSAGE(bgm_path(name).empty(), name);
}

TEST_CASE("The event clock is hidden until a countdown starts")
{
    Fixture fixture;
    EventClock clock;
    CHECK_FALSE(clock.active());
    run(clock, 1000);
    draw(clock);
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
}

TEST_CASE("The event clock shows minutes and seconds at the top centre")
{
    Fixture fixture;
    EventClock clock;
    clock.set(300);
    REQUIRE(clock.active());
    draw(clock);
    CHECK(drew_pill());
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "05:00") >= 1);

    const auto usable = Constants::usable_ui(), pill = clock.bounds();
    CHECK(std::abs(pill.get_horizontal().center() - usable.get_horizontal().center()) <= 1);
    CHECK(pill.t() > usable.t());
}

TEST_CASE("The event clock stays centred on a phone screen")
{
    Fixture fixture;
    Constants::set_viewsize(568, 320);
    EventClock clock;
    clock.set(2700);
    const auto usable = Constants::usable_ui(), pill = clock.bounds();
    CHECK(clock.text() == "45:00");
    CHECK(pill.l() >= usable.l());
    CHECK(pill.r() <= usable.r());
    CHECK(pill.b() < usable.get_vertical().center());
}

TEST_CASE("The event clock rounds partial seconds up while counting down")
{
    Fixture fixture;
    EventClock clock;
    clock.set(300);
    run(clock, Constants::TIMESTEP);
    CHECK(clock.text() == "05:00");
    run(clock, 1000 - Constants::TIMESTEP);
    CHECK(clock.text() == "04:59");
    run(clock, 59000);
    CHECK(clock.text() == "04:00");
}

TEST_CASE("The event clock hides when it reaches zero")
{
    Fixture fixture;
    EventClock clock;
    clock.set(1);
    run(clock, 1000 - Constants::TIMESTEP);
    CHECK(clock.active());
    CHECK(clock.text() == "00:01");
    run(clock, Constants::TIMESTEP);
    CHECK_FALSE(clock.active());
    draw(clock);
    CHECK(test_support::rgba_draws.empty());
    run(clock, 1000);
    CHECK_FALSE(clock.active());
}

TEST_CASE("A zero countdown clears the clock and a new one replaces it")
{
    Fixture fixture;
    EventClock clock;
    clock.set(600);
    clock.set(0);
    CHECK_FALSE(clock.active());
    draw(clock);
    CHECK(test_support::drawn_text.empty());
    clock.set(1200);
    clock.set(90);
    CHECK(clock.text() == "01:30");
}

TEST_CASE("Event clock text covers hours and the whole wire range")
{
    CHECK(EventClock::format(0) == "00:00");
    CHECK(EventClock::format(-5000) == "00:00");
    CHECK(EventClock::format(1) == "00:01");
    CHECK(EventClock::format(3599000) == "59:59");
    CHECK(EventClock::format(3600000) == "1:00:00");
    CHECK(EventClock::format(2700000 + 3600000) == "1:45:00");
    CHECK(EventClock::format(int64_t{4294967295} * 1000) == "1193046:28:15");

    Fixture fixture;
    EventClock clock;
    clock.set(4294967295u);
    CHECK(clock.active());
    CHECK(clock.text() == "1193046:28:15");
}

TEST_CASE("Weather without art stays inactive")
{
    Fixture fixture;
    CHECK_FALSE(MapWeather().active());
    CHECK_FALSE(MapWeather(std::vector<Texture>{}).active());
    CHECK_FALSE(MapWeather(std::vector<Texture>(3)).active());
    MapWeather weather(std::vector<Texture>(2));
    run(weather, 1000);
    weather.draw();
    CHECK(weather.get_flakes().empty());
}

TEST_CASE("Weather scatters its sprites over the screen")
{
    Fixture fixture;
    MapWeather weather(valid_frames(2));
    REQUIRE(weather.active());
    CHECK(weather.get_flakes().size() == MapWeather::FLAKES);
    CHECK(on_screen(weather, 0));
    std::set<size_t> used;
    for (const auto& flake : weather.get_flakes()) used.insert(flake.frame);
    CHECK(used == std::set<size_t>{0, 1});
}

TEST_CASE("Weather skips invalid sprites")
{
    Fixture fixture;
    std::vector<Texture> frames{Texture(), Texture(nl::node()), Texture()};
    MapWeather weather(frames);
    REQUIRE(weather.active());
    for (const auto& flake : weather.get_flakes()) CHECK(flake.frame == 0);
}

TEST_CASE("Weather sprites fall and keep falling over the screen")
{
    Fixture fixture;
    MapWeather weather(valid_frames(1));
    const auto before = weather.get_flakes();
    weather.update();
    for (size_t i = 0; i < before.size(); ++i)
        CHECK(weather.get_flakes()[i].y > before[i].y);

    // Long enough for every sprite to leave the bottom at least once.
    run(weather, 20000);
    CHECK(weather.get_flakes().size() == MapWeather::FLAKES);
    CHECK(on_screen(weather, 33));
}
