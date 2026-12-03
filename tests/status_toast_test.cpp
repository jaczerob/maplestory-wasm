#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Constants.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/Party.h"

#define private public
#include "client/IO/UITypes/UIStatusMessenger.h"
#undef private

#include <algorithm>
#include <cstdlib>
#include <string>
#include <tuple>
#include <vector>

using namespace jrc;

namespace
{
    // Party answers sent, such as "join 7 Alice" or "decline 7 Alice".
    std::vector<std::string> answers;

    class Probe : public UIStatusMessenger
    {
    public:
        Rectangle<int16_t> button(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Point<int16_t> size() const { return dimension; }
    };

    struct Fixture
    {
        Fixture() { test_support::HudFixture::reset(); answers.clear(); }
        ~Fixture() { Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT); }
    };

    void screen(int16_t width, int16_t height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    // One click with a fresh press id; returns whether the window claimed the press.
    bool tap(UIWindow& window, Point<int16_t> at)
    {
        ++test_support::cursor_press_id;
        const bool handled = window.send_cursor(true, at).handled;
        window.send_cursor(false, at);
        return handled;
    }

    Rectangle<int16_t> button_area(const Probe& messenger, uint16_t id)
    {
        return messenger.button(id);
    }

    bool same_rgb(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b();
    }

    // Panels drawn this frame in draw order: each toast's white CARD bubble and the invitation's HUD_STRONG fill.
    // A rounded fill is several consecutive draws (strips and corners), merged into one panel.
    std::vector<test_support::RgbaDraw> panels(const Probe& messenger, const Color& color)
    {
        test_support::rgba_draws.clear();
        messenger.draw(1.0f);
        std::vector<test_support::RgbaDraw> found;
        bool previous = false;
        for (const auto& draw : test_support::rgba_draws)
        {
            const bool match = same_rgb(draw.color, color);
            if (match && previous)
            {
                auto& merged = found.back().bounds;
                merged = {std::min(merged.l(), draw.bounds.l()), std::max(merged.r(), draw.bounds.r()),
                    std::min(merged.t(), draw.bounds.t()), std::max(merged.b(), draw.bounds.b())};
            }
            else if (match) found.push_back(draw);
            previous = match;
        }
        return found;
    }

    std::vector<test_support::RgbaDraw> panels(const Probe& messenger)
    {
        auto found = panels(messenger, UIStyle::CARD);
        for (const auto& invite : panels(messenger, UIStyle::HUD_STRONG)) found.push_back(invite);
        return found;
    }
}

namespace jrc
{
    void party::answer(int32_t id, const std::string& inviter, bool accept)
    {
        answers.push_back((accept ? "join " : "decline ") + std::to_string(id) + " " + inviter);
    }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void UIStatusbar::clear_pending_party_invite() {}
}

TEST_CASE("A party invitation is a toast inside the notifications rect with working buttons")
{
    Fixture fixture;
    for (const bool touch : {false, true})
    {
        screen(touch ? 568 : 1280, touch ? 320 : 720, touch);
        Probe messenger;
        const auto area = UnifiedHudLayout::current().notifications;
        REQUIRE_FALSE(area.empty());
        CHECK_FALSE(messenger.is_in_range(center(area)));

        messenger.show_party_invite(7, "Alice");
        CHECK(messenger.is_in_range(center(messenger.get_bounds())));
        CHECK(inside(area, messenger.get_bounds()));
        for (const uint16_t id : {UIStatusMessenger::BT_ACCEPT, UIStatusMessenger::BT_DECLINE})
        {
            CHECK(inside(messenger.get_bounds(), button_area(messenger, id)));
            CHECK(button_area(messenger, id).height() >= 22);
        }
        CHECK_FALSE(button_area(messenger, 0).overlaps(button_area(messenger, 1)));
        CHECK(messenger.invite_message.get_text() == "Alice invited you to join a party.");
        for (const auto& panel : panels(messenger)) CHECK(inside(area, panel.bounds));
        CHECK_FALSE(test_support::rgba_draws.empty());
    }
}

TEST_CASE("Accepting dispatches one join request and dismisses the invitation")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(7, "Alice");
    const auto accept = center(button_area(messenger, UIStatusMessenger::BT_ACCEPT));

    ++test_support::cursor_press_id;
    messenger.send_cursor(true, accept);
    messenger.send_cursor(true, accept);
    messenger.send_cursor(false, accept);
    CHECK(answers == std::vector<std::string>{"join 7 Alice"});
    CHECK_FALSE(messenger.has_party_invite);
    CHECK_FALSE(messenger.is_in_range(accept));
    CHECK_FALSE(tap(messenger, accept));
    CHECK(answers.size() == 1);
}

TEST_CASE("Accepting an invitation without a party id sends nothing but still dismisses it")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(0, "Alice");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_ACCEPT))));
    CHECK(answers.empty());
    CHECK_FALSE(messenger.has_party_invite);
}

TEST_CASE("Declining dispatches one denial for a named inviter and none for an anonymous one")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(7, "Alice");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_DECLINE))));
    CHECK(answers == std::vector<std::string>{"decline 7 Alice"});
    CHECK_FALSE(messenger.has_party_invite);

    answers.clear();
    messenger.show_party_invite(8, "");
    CHECK(messenger.invite_message.get_text() == "Someone invited you to join a party.");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_DECLINE))));
    CHECK(answers.empty());
    CHECK_FALSE(messenger.has_party_invite);
}

TEST_CASE("Presses outside the buttons dispatch nothing and presses beside the toast fall through")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(7, "Alice");
    const auto bounds = messenger.get_bounds();
    tap(messenger, {static_cast<int16_t>(bounds.l() + 3), static_cast<int16_t>(bounds.t() + 3)});
    CHECK(answers.empty());
    CHECK(messenger.has_party_invite);
    CHECK_FALSE(messenger.is_in_range({0, 0}));
    CHECK_FALSE(tap(messenger, {0, 0}));
    CHECK(answers.empty());
    messenger.clear_party_invite();
    CHECK_FALSE(messenger.is_in_range(center(bounds)));
}

TEST_CASE("A very long inviter name is shortened to the toast")
{
    Fixture fixture;
    screen(568, 320, true);
    Probe messenger;
    messenger.show_party_invite(7, std::string(120, 'W'));
    CHECK(messenger.invite_message.width() <= messenger.size().x() - 16);
}

TEST_CASE("Status messages are fitted toasts inside the notifications rect and never capture input")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    const auto area = UnifiedHudLayout::current().notifications;
    for (int i = 0; i < 7; ++i) messenger.show_status(Text::WHITE, "Gained an item " + std::to_string(i));
    messenger.show_status(Text::YELLOW, std::string(400, 'x'));
    CHECK(messenger.statusinfos.size() == UIStatusMessenger::MAX_MESSAGES);

    const auto drawn = panels(messenger);
    CHECK_FALSE(drawn.empty());
    for (const auto& panel : drawn)
    {
        CHECK(inside(area, panel.bounds));
        CHECK(panel.bounds.width() <= area.width());
    }
    CHECK_FALSE(messenger.is_in_range(center(area)));
    CHECK_FALSE(tap(messenger, center(area)));
}

TEST_CASE("Toasts stack newest at the bottom and never overlap the invitation")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_status(Text::WHITE, "older");
    messenger.show_status(Text::WHITE, "newer");
    auto drawn = panels(messenger);
    REQUIRE(drawn.size() == 2);
    CHECK(drawn[0].bounds.t() > drawn[1].bounds.t());
    CHECK(drawn[0].bounds.b() <= UnifiedHudLayout::current().notifications.b());

    messenger.show_party_invite(1, "Alice");
    drawn = panels(messenger);
    REQUIRE_FALSE(drawn.empty());
    const auto invite = drawn.back().bounds;
    for (size_t i = 0; i + 1 < drawn.size(); ++i) CHECK(drawn[i].bounds.t() >= invite.b());
}

TEST_CASE("Toasts fade out and expire, and a rect with no room draws nothing")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_status(Text::WHITE, "Fading");
    for (int i = 0; i < 2000 && !messenger.statusinfos.empty(); ++i) messenger.update();
    CHECK(messenger.statusinfos.empty());
    CHECK(panels(messenger).empty());

    messenger.show_status(Text::WHITE, "Squeezed");
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    messenger.update_screen(568, 320);
    for (const auto& panel : panels(messenger)) CHECK(inside(messenger.toast_area, panel.bounds));
}

TEST_CASE("A toast is TEXT centred on a white rounded bubble over a soft shadow, centred in the notifications")
{
    Fixture fixture;
    for (const auto& view : {std::tuple{640, 360, false}, std::tuple{568, 320, true}, std::tuple{1280, 720, false}})
    {
        const auto [width, height, touch] = view;
        CAPTURE(std::get<0>(view));
        screen(static_cast<int16_t>(width), static_cast<int16_t>(height), touch);
        Probe messenger;
        const auto area = UnifiedHudLayout::current().notifications;
        messenger.show_status(Text::YELLOW, "Auto-battle disabled");
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        const auto drawn = panels(messenger);
        REQUIRE(drawn.size() == 1);
        const auto bubble = drawn.front().bounds;
        const int16_t drop = Constants::ui_pixels(2), radius = Constants::ui_pixels(12);
        const auto bubble_draws = test_support::rgba_draws;
        // Padded around the text: 16 CSS px at the sides, 8 above and below; the shadow adds its drop below.
        CHECK(bubble.width() == messenger.statusinfos.front().width());
        CHECK(bubble.width() == 6 * 20 + 2 * Constants::ui_pixels(16));
        CHECK(bubble.height() == 12 + 2 * Constants::ui_pixels(8));
        CHECK(bubble.height() + drop == messenger.statusinfos.front().height());
        CHECK(inside(area, bubble));
        CHECK(std::abs(bubble.get_horizontal().center() - area.get_horizontal().center()) <= 1);
        // Rounded corners: a corner texture of the bubble's radius (at most half its height) in its top left.
        const auto corner = std::find_if(bubble_draws.begin(), bubble_draws.end(),
            [&](const auto& draw) { return same_rgb(draw.color, UIStyle::CARD) && draw.id != 0; });
        REQUIRE(corner != bubble_draws.end());
        CHECK(corner->bounds.getlt() == bubble.getlt());
        CHECK(corner->bounds.width() == std::min<int>(radius, bubble.height() / 2));
        // The shadow is black at low alpha, drawn first, dropped below the bubble and inside the rect.
        const auto shadows = panels(messenger, Color(0x000000FFu));
        REQUIRE(shadows.size() == 1);
        CHECK(shadows.front().bounds == Rectangle<int16_t>(bubble.l(), bubble.r(),
            static_cast<int16_t>(bubble.t() + drop), static_cast<int16_t>(bubble.b() + drop)));
        CHECK(shadows.front().color.a() < 0.25f);
        CHECK(shadows.front().color.a() > 0.0f);
        CHECK(inside(area, shadows.front().bounds));
        CHECK(std::find_if(bubble_draws.begin(), bubble_draws.end(),
            [](const auto& draw) { return same_rgb(draw.color, Color(0x000000FFu)); }) < corner);
        // TEXT, centred: the double's text is 6 px per character with a 12 px glyph box.
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        messenger.draw(1.0f);
        CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Auto-battle disabled") == 1);
        REQUIRE(test_support::text_positions.size() == 1);
        CHECK(std::abs(test_support::text_positions[0].x() + 60 - bubble.get_horizontal().center()) <= 1);
        CHECK(std::abs(test_support::text_positions[0].y() + 6 - bubble.get_vertical().center()) <= 1);
    }
}
