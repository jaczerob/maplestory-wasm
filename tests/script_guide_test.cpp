#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/Gameplay/ScriptGuide.h"
#include "client/IO/Components/UIStyle.h"

#include <algorithm>
#include <string>

using namespace jrc;

namespace
{
    // Hint art draws recorded by the Animation double below.
    int art_draws = 0;
}

namespace jrc
{
    Animation::Animation(nl::node) {}
    bool Animation::update() { return false; }
    void Animation::draw(const DrawArgument&, float) const { ++art_draws; }
}

namespace
{
    constexpr Point<int16_t> PLAYER{300, 400};

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture() { art_draws = 0; }
    };

    // Advances by whole client ticks.
    template<typename T>
    void run(T& presenter, int16_t milliseconds)
    {
        for (int16_t elapsed = 0; elapsed < milliseconds; elapsed += Constants::TIMESTEP) presenter.update();
    }

    void draw(const ScriptGuide& guide)
    {
        test_support::HudFixture::reset();
        art_draws = 0;
        guide.draw(PLAYER, 1.0f);
    }

    bool drew_badge()
    {
        const auto steel = UIStyle::STEEL;
        return std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(), [&](const auto& d) {
            return d.color.r() == steel.r() && d.color.g() == steel.g() && d.color.b() == steel.b() && d.color.a() == steel.a();
        });
    }

    // Position of the first drawn text equal to value; asserts it was drawn.
    Point<int16_t> text_at(const std::string& value)
    {
        const auto& texts = test_support::drawn_text;
        const auto found = std::find(texts.begin(), texts.end(), value);
        REQUIRE_MESSAGE(found != texts.end(), value);
        return test_support::text_positions.at(static_cast<size_t>(found - texts.begin()));
    }

    bool drew_text(const std::string& value)
    {
        const auto& texts = test_support::drawn_text;
        return std::find(texts.begin(), texts.end(), value) != texts.end();
    }
}

TEST_CASE_FIXTURE(Fixture, "chat balloon shows a line for its duration, at any wrap width")
{
    for (const uint16_t width : {ChatBalloon::WIDTH, uint16_t{1}, uint16_t{350}, uint16_t{65535}})
    {
        CAPTURE(width);
        ChatBalloon balloon;
        CHECK_FALSE(balloon.active());
        balloon.change_text("You can move by using the arrow keys.", width);
        CHECK(balloon.active());
        run(balloon, ChatBalloon::DURATION - Constants::TIMESTEP);
        CHECK(balloon.active());
        run(balloon, Constants::TIMESTEP);
        CHECK_FALSE(balloon.active());
    }
}

TEST_CASE_FIXTURE(Fixture, "chat balloon draws only while active and expires early on request")
{
    ChatBalloon balloon;
    balloon.draw(PLAYER);
    CHECK(test_support::drawn_text.empty());

    balloon.change_text("Hello");
    balloon.draw(PLAYER);
    CHECK(test_support::drawn_text == std::vector<std::string>{"Hello"});
    CHECK(test_support::text_positions.front().y() < PLAYER.y());

    balloon.expire();
    test_support::HudFixture::reset();
    balloon.draw(PLAYER);
    CHECK_FALSE(balloon.active());
    CHECK(test_support::drawn_text.empty());
}

TEST_CASE_FIXTURE(Fixture, "a new guide draws nothing")
{
    ScriptGuide guide;
    CHECK_FALSE(guide.spawned());
    CHECK_FALSE(guide.talking());
    CHECK_FALSE(guide.hinting());
    draw(guide);
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
    CHECK(art_draws == 0);
}

TEST_CASE_FIXTURE(Fixture, "guide spawn shows and hides the badge beside the player")
{
    ScriptGuide guide;
    guide.spawn(true);
    CHECK(guide.spawned());
    draw(guide);
    CHECK(drew_badge());
    const auto label = text_at("Guide");
    CHECK(label.x() < PLAYER.x());
    CHECK(label.y() < PLAYER.y());

    guide.spawn(true); // Repeating a spawn keeps one badge.
    draw(guide);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Guide") == 1);

    guide.spawn(false);
    CHECK_FALSE(guide.spawned());
    draw(guide);
    CHECK_FALSE(drew_badge());
    CHECK_FALSE(drew_text("Guide"));
}

TEST_CASE_FIXTURE(Fixture, "guide talk lasts the v83 four seconds")
{
    ScriptGuide guide;
    guide.talk("Welcome to Maple World! I'm Mimo.");
    CHECK(guide.talking());
    CHECK_FALSE(guide.hinting());
    draw(guide);
    CHECK(drew_text("Welcome to Maple World! I'm Mimo."));

    run(guide, ChatBalloon::DURATION - Constants::TIMESTEP);
    CHECK(guide.talking());
    run(guide, Constants::TIMESTEP);
    CHECK_FALSE(guide.talking());
    draw(guide);
    CHECK(test_support::drawn_text.empty());
}

TEST_CASE_FIXTURE(Fixture, "guide hint shows its art for the v83 seven seconds")
{
    ScriptGuide guide;
    guide.hint(1);
    CHECK(guide.hinting());
    CHECK(guide.hint_id() == 1);
    draw(guide);
    CHECK(art_draws == 1);

    run(guide, ScriptGuide::HINT_DURATION - Constants::TIMESTEP);
    CHECK(guide.hinting());
    run(guide, Constants::TIMESTEP);
    CHECK_FALSE(guide.hinting());
    draw(guide);
    CHECK(art_draws == 0);
    run(guide, Constants::TIMESTEP); // Expired hints stay expired.
    CHECK_FALSE(guide.hinting());
}

TEST_CASE_FIXTURE(Fixture, "guide hint zero is a real hint and a later hint restarts the timer")
{
    ScriptGuide guide;
    guide.hint(0);
    CHECK(guide.hinting());
    CHECK(guide.hint_id() == 0);
    run(guide, ScriptGuide::HINT_DURATION - Constants::TIMESTEP);
    guide.hint(19);
    CHECK(guide.hint_id() == 19);
    run(guide, ScriptGuide::HINT_DURATION - Constants::TIMESTEP);
    CHECK(guide.hinting());
}

TEST_CASE_FIXTURE(Fixture, "guide talk and hints replace each other")
{
    ScriptGuide guide;
    guide.talk("Double-click for further information!");
    guide.hint(3);
    CHECK(guide.hinting());
    CHECK_FALSE(guide.talking());
    draw(guide);
    CHECK(art_draws == 1);
    CHECK(test_support::drawn_text.empty());

    guide.talk("Next");
    CHECK(guide.talking());
    CHECK_FALSE(guide.hinting());
    draw(guide);
    CHECK(art_draws == 0);
    CHECK(drew_text("Next"));
}

TEST_CASE_FIXTURE(Fixture, "guide messages without a spawned guide sit above the player")
{
    ScriptGuide guide;
    guide.talk("Line");
    draw(guide);
    const auto line = text_at("Line");
    CHECK(line.x() == PLAYER.x());
    CHECK(line.y() < PLAYER.y() - 60);
    CHECK_FALSE(drew_badge());
}

TEST_CASE_FIXTURE(Fixture, "guide messages come from the badge while spawned")
{
    ScriptGuide guide;
    guide.spawn(true);
    guide.talk("Line");
    draw(guide);
    const auto badge = text_at("Guide");
    const auto line = text_at("Line");
    CHECK(line.x() == badge.x());
    CHECK(line.y() < badge.y());
}

TEST_CASE_FIXTURE(Fixture, "hiding the guide keeps its current message")
{
    ScriptGuide guide;
    guide.spawn(true);
    guide.talk("Line");
    guide.spawn(false);
    CHECK(guide.talking());
    draw(guide);
    CHECK(text_at("Line").x() == PLAYER.x());
}

TEST_CASE_FIXTURE(Fixture, "clearing the guide removes the badge and every message")
{
    ScriptGuide guide;
    guide.spawn(true);
    guide.hint(2);
    guide.clear();
    CHECK_FALSE(guide.spawned());
    CHECK_FALSE(guide.hinting());
    CHECK_FALSE(guide.talking());
    guide.talk("Line");
    guide.clear();
    CHECK_FALSE(guide.talking());
    draw(guide);
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
    CHECK(art_draws == 0);
}
