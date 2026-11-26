#include <doctest/doctest.h>

#include "support/hud_doubles.h"
#include "support/inventory_stub.h"

#include "client/Constants.h"
#include "client/IO/UI.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIParty.h"
#include "client/IO/UITypes/UIStatusBar.h"
#include "client/Net/OutPacket.h"

#define private public
#include "client/IO/UITypes/UIStatusMessenger.h"
#undef private

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

using namespace jrc;

namespace
{
    std::vector<std::vector<int8_t>> packets;

    class Probe : public UIStatusMessenger
    {
    public:
        Rectangle<int16_t> button(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Point<int16_t> size() const { return dimension; }
    };

    struct Fixture
    {
        Fixture() { test_support::HudFixture::reset(); packets.clear(); }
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

    // Panels drawn this frame, in draw order: each toast band is one fading HUD_FILL draw; the invitation's
    // rounded HUD_STRONG fill is seven draws (three strips, four corners), merged into one panel.
    std::vector<test_support::RgbaDraw> panels(const Probe& messenger)
    {
        test_support::rgba_draws.clear();
        messenger.draw(1.0f);
        std::vector<test_support::RgbaDraw> found;
        size_t parts = 0;
        for (const auto& draw : test_support::rgba_draws)
        {
            if (draw.color.r() == UIStyle::HUD_FILL.r() && draw.color.b() == UIStyle::HUD_FILL.b())
            {
                found.push_back(draw);
                continue;
            }
            if (draw.color.r() != UIStyle::HUD_STRONG.r() || draw.color.b() != UIStyle::HUD_STRONG.b()) continue;
            if (parts++ % 7 == 0)
            {
                found.push_back(draw);
                continue;
            }
            auto& merged = found.back().bounds;
            merged = {std::min(merged.l(), draw.bounds.l()), std::max(merged.r(), draw.bounds.r()),
                std::min(merged.t(), draw.bounds.t()), std::max(merged.b(), draw.bounds.b())};
        }
        return found;
    }
}

namespace jrc
{
    void OutPacket::dispatch() { packets.push_back(bytes); }
    void UIStatusbar::send_chatline(const std::string&, UIChatbar::LineType) {}
    void UIStatusbar::clear_pending_party_invite() {}
    void UIParty::clear_pending_party_invite() {}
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
    CHECK(packets.size() == 1);
    CHECK_FALSE(messenger.has_party_invite);
    CHECK_FALSE(messenger.is_in_range(accept));
    CHECK_FALSE(tap(messenger, accept));
    CHECK(packets.size() == 1);
}

TEST_CASE("Accepting an invitation without a party id sends nothing but still dismisses it")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(0, "Alice");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_ACCEPT))));
    CHECK(packets.empty());
    CHECK_FALSE(messenger.has_party_invite);
}

TEST_CASE("Declining dispatches one denial for a named inviter and none for an anonymous one")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_party_invite(7, "Alice");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_DECLINE))));
    CHECK(packets.size() == 1);
    CHECK_FALSE(messenger.has_party_invite);

    packets.clear();
    messenger.show_party_invite(8, "");
    CHECK(messenger.invite_message.get_text() == "Someone invited you to join a party.");
    CHECK(tap(messenger, center(button_area(messenger, UIStatusMessenger::BT_DECLINE))));
    CHECK(packets.empty());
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
    CHECK(packets.empty());
    CHECK(messenger.has_party_invite);
    CHECK_FALSE(messenger.is_in_range({0, 0}));
    CHECK_FALSE(tap(messenger, {0, 0}));
    CHECK(packets.empty());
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

TEST_CASE("A toast is white text centred on a band that fades out at both ends")
{
    Fixture fixture;
    screen(1280, 720, false);
    Probe messenger;
    messenger.show_status(Text::YELLOW, "Auto-battle disabled");
    test_support::drawn_text.clear();
    const auto drawn = panels(messenger);
    REQUIRE(drawn.size() == 1);
    const auto band = drawn.front();
    // One generated fade texture, not a rounded fill; wider than the text by its padding on both sides.
    CHECK(band.id != 0);
    CHECK(band.width == band.bounds.width());
    CHECK(band.bounds.width() == messenger.statusinfos.front().width());
    CHECK(band.bounds.width() > static_cast<int16_t>(6 * std::string("Auto-battle disabled").size()));
    CHECK(std::abs(band.bounds.get_horizontal().center() -
        UnifiedHudLayout::current().notifications.get_horizontal().center()) <= 1);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "Auto-battle disabled") == 1);
}
