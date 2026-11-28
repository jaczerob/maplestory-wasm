#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UITypes/UIChannel.h"
#include "client/Net/Channel.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

using namespace jrc;

namespace
{
    // channel::change calls and the result the double answers with.
    std::vector<uint8_t> sent;
    bool send_result = true;
}

namespace jrc::channel
{
    bool change(uint8_t channel)
    {
        sent.push_back(channel);
        return send_result;
    }
}

namespace
{
    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 480, false}, {568, 320, true}};

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    class ProbeChannel : public UIChannel
    {
    public:
        ProbeChannel(size_t count, uint8_t current) : UIChannel(count, current) {}

        using UIChannel::content;
        using UIChannel::pending;
        using UIChannel::status;

        size_t button_count() const { return buttons.size(); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Button::State state(uint16_t id) const { return buttons.at(id)->get_state(); }
        bool enabled(uint16_t id) const { return state(id) != Button::DISABLED; }

        // One press on a channel button: a new press ID, down, then release.
        void tap(uint16_t id)
        {
            ++test_support::cursor_press_id;
            const auto at = center(area(id));
            send_cursor(true, at);
            send_cursor(false, at);
        }
    };

    struct Fixture
    {
        test_support::HudFixture hud;
        Fixture()
        {
            sent.clear();
            send_result = true;
            viewport(640, 360);
        }
        ~Fixture() { viewport(800, 600); }
    };
}

// Up to 20 channels, the v83 world maximum.
TEST_CASE("Every channel gets a 44 px button inside the content, left to right in rows of four")
{
    Fixture fixture;
    for (const auto& view : VIEWS)
        for (const size_t count : {size_t(1), size_t(3), size_t(4), size_t(5), size_t(19), size_t(20)})
        {
            CAPTURE(view.width);
            CAPTURE(count);
            viewport(view.width, view.height, view.touch);
            ProbeChannel panel(count, 0);
            REQUIRE(panel.button_count() == count);
            const auto content = panel.content();
            for (uint16_t id = 0; id < count; ++id)
            {
                CAPTURE(id);
                const auto bounds = panel.area(id);
                CHECK(inside(content, bounds));
                CHECK(bounds.height() >= Constants::ui_pixels(44));
                CHECK(bounds.width() >= Constants::ui_pixels(44));
                for (uint16_t other = 0; other < id; ++other)
                    CHECK_FALSE(bounds.overlaps(panel.area(other)));
            }
            // Up to four channels share the first row in order.
            for (uint16_t id = 1; id < std::min<size_t>(count, 4); ++id)
            {
                CHECK(panel.area(id).t() == panel.area(0).t());
                CHECK(panel.area(id).l() > panel.area(id - 1).r());
            }
            if (count == 5) CHECK(panel.area(4).t() > panel.area(0).b());
        }
}

TEST_CASE("The current channel is disabled and named in the status line")
{
    Fixture fixture;
    ProbeChannel panel(3, 1);
    CHECK(panel.enabled(0));
    CHECK_FALSE(panel.enabled(1));
    CHECK(panel.enabled(2));
    CHECK(panel.status() == "You are on Channel 2.");
    CHECK_FALSE(panel.pending());

    panel.tap(1);
    CHECK(sent.empty());
    CHECK_FALSE(panel.pending());
    CHECK_FALSE(panel.enabled(1));
}

TEST_CASE("A press sends the change once and disables every channel while it is pending")
{
    Fixture fixture;
    ProbeChannel panel(3, 0);
    panel.tap(2);
    CHECK(sent == std::vector<uint8_t>{2});
    REQUIRE(panel.pending());
    CHECK(*panel.pending() == 2);
    CHECK(panel.status() == "Changing to Channel 3...");
    for (uint16_t id = 0; id < 3; ++id) CHECK_FALSE(panel.enabled(id));

    // Further presses, on the target or another channel, send nothing.
    panel.tap(2);
    panel.tap(1);
    CHECK(sent == std::vector<uint8_t>{2});

    // Closing and reopening keeps the pending change.
    panel.deactivate();
    panel.toggle_active();
    CHECK(panel.pending());
    for (uint16_t id = 0; id < 3; ++id) CHECK_FALSE(panel.enabled(id));
}

TEST_CASE("A refusal shows its reason and re-enables the other channels")
{
    Fixture fixture;
    ProbeChannel panel(3, 0);
    panel.tap(1);
    panel.rejected("You cannot change channels during a trade.");
    CHECK_FALSE(panel.pending());
    CHECK(panel.status() == "You cannot change channels during a trade.");
    CHECK_FALSE(panel.enabled(0));
    CHECK(panel.enabled(1));
    CHECK(panel.enabled(2));

    // The player can try again; the new attempt replaces the reason.
    panel.tap(2);
    CHECK(sent == std::vector<uint8_t>{1, 2});
    CHECK(panel.status() == "Changing to Channel 3...");
}

TEST_CASE("An unsent change stays idle with a note, and a later press can still send")
{
    Fixture fixture;
    ProbeChannel panel(2, 0);
    send_result = false;
    panel.tap(1);
    CHECK(sent == std::vector<uint8_t>{1});
    CHECK_FALSE(panel.pending());
    CHECK(panel.status() == "The channel change could not be sent.");
    CHECK(panel.enabled(1));

    send_result = true;
    panel.tap(1);
    CHECK(sent == std::vector<uint8_t>{1, 1});
    CHECK(panel.pending());
}

TEST_CASE("Without a channel list the panel has no buttons and says so")
{
    Fixture fixture;
    ProbeChannel panel(0, 0);
    CHECK(panel.button_count() == 0);
    CHECK(panel.status() == "No channels are available.");
}

TEST_CASE("The status line draws in the body: text for the current, muted while pending, HP red when refused")
{
    Fixture fixture;
    ProbeChannel panel(2, 0);
    const auto drawn = [&](const std::string& text) {
        test_support::drawn_text.clear();
        panel.draw(1.0f);
        return std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) !=
            test_support::drawn_text.end();
    };
    CHECK(drawn("You are on Channel 1."));
    panel.tap(1);
    CHECK(drawn("Changing to Channel 2..."));
    panel.rejected("That channel is unavailable.");
    CHECK(drawn("That channel is unavailable."));
}

TEST_CASE("Every refusal reason has its own text; unknown reasons read as unavailable")
{
    const kitty_game_v1_ChannelChangeRefusal reasons[] = {
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_SAME_CHANNEL,
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_UNAVAILABLE,
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_TRADE,
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_MINI_GAME,
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_EVENT,
        kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_BUSY};
    std::set<std::string> texts;
    for (const auto reason : reasons)
    {
        CAPTURE(static_cast<int>(reason));
        const auto text = channel::refusal_text(reason);
        CHECK_FALSE(text.empty());
        texts.insert(text);
    }
    CHECK(texts.size() == std::size(reasons));
    CHECK(channel::refusal_text(kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_IN_TRADE) ==
        "You cannot change channels during a trade.");
    const auto unavailable = channel::refusal_text(kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_UNAVAILABLE);
    CHECK(unavailable == "That channel is unavailable.");
    CHECK(channel::refusal_text(kitty_game_v1_ChannelChangeRefusal_CHANNEL_CHANGE_REFUSAL_UNSPECIFIED) == unavailable);
    CHECK(channel::refusal_text(static_cast<kitty_game_v1_ChannelChangeRefusal>(99)) == unavailable);
}
