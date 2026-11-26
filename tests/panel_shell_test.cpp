#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UIWindow.h"
#include "client/Graphics/Text.h"
#include "client/Graphics/Texture.h"

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#define private public
#include "client/IO/Components/PanelShell.h"
#undef private

#include <vector>

using namespace jrc;

namespace jrc
{
    void Text::change_color(Color value) { color = value; }
}

namespace
{
    Point<int16_t> center(const Rectangle<int16_t>& rect)
    {
        return {rect.get_horizontal().center(), rect.get_vertical().center()};
    }

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    class ProbePanel : public UIPanel
    {
    public:
        explicit ProbePanel(const std::vector<std::string>& tabs = {}) : UIPanel("Probe", tabs)
        {
            update_screen(Constants::viewwidth(), Constants::viewheight());
        }

        using UIPanel::content;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;

        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }
        Rectangle<int16_t> tab_area(size_t tab) const { return chrome.at(tab + 1)->bounds(position); }
        Button::State tab_state(size_t tab) const { return chrome.at(tab + 1)->get_state(); }
        bool tab_selected(size_t tab) const { return chrome.at(tab + 1)->selected; }

        // One press: a new press ID, down, then release at the same point.
        bool tap(Point<int16_t> at)
        {
            ++test_support::cursor_press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        int closes = 0;
        int art_loads = 0;
        int layouts = 0;
        std::vector<size_t> tab_changes;

    protected:
        void close() override
        {
            ++closes;
            UIPanel::close();
        }
        void load_art() override { ++art_loads; }
        void layout_content() override { ++layouts; }
        void tab_changed(size_t tab) override { tab_changes.push_back(tab); }
    };
}

TEST_CASE("Panel shell fills the layout panel height, caps its width, and scales with the UI")
{
    test_support::HudFixture hud;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(2560, 1440)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), size.x() == 568);
        const auto area = UnifiedHudLayout::current().panel;
        ProbePanel panel({"One", "Two", "Three"});
        const auto bounds = panel.get_bounds();
        CHECK(bounds.t() == area.t());
        CHECK(bounds.b() == area.b());
        CHECK(bounds.width() == std::min<int16_t>(area.width(), Constants::ui_pixels(640)));
        // Centered, within a pixel of integer rounding.
        CHECK(std::abs((bounds.l() - area.l()) - (area.r() - bounds.r())) <= 1);

        const int16_t target = Constants::ui_pixels(44);
        const auto close = panel.close_area();
        CHECK(close.width() >= target);
        CHECK(close.height() >= target);
        CHECK(bounds.contains(close.getlt()));
        CHECK(bounds.contains(close.getrb()));
        CHECK(close.r() > bounds.r() - Constants::ui_pixels(16));
        for (size_t tab = 0; tab < 3; ++tab)
        {
            const auto area_tab = panel.tab_area(tab);
            CHECK(area_tab.height() >= target);
            CHECK(area_tab.width() >= target);
            CHECK(area_tab.t() >= close.b());
            CHECK(area_tab.b() <= panel.content().t());
            if (tab > 0) CHECK(area_tab.l() > panel.tab_area(tab - 1).r());
        }
        CHECK(bounds.contains(panel.content().getlt()));
        CHECK(bounds.contains(panel.content().getrb()));
        CHECK(panel.content().height() > 0);
    }
    viewport(800, 600);
}

TEST_CASE("Panel shell without tabs starts its content below the title bar and cannot be dragged")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel;
    CHECK(panel.layouts == 1);
    CHECK(panel.content().t() >= panel.close_area().b());
    CHECK(panel.content().t() < panel.close_area().b() + Constants::ui_pixels(44));

    const auto origin = panel.get_bounds();
    const auto title_bar = panel.get_bounds().getlt() + Point<int16_t>(20, 10);
    ++test_support::cursor_press_id;
    panel.send_cursor(true, title_bar);
    panel.send_cursor(true, title_bar + Point<int16_t>(-200, 150));
    panel.send_cursor(false, title_bar + Point<int16_t>(-200, 150));
    CHECK(panel.get_bounds() == origin);
    CHECK(panel.is_active());

    viewport(568, 320, true);
    panel.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(panel.layouts == 2);
    CHECK(panel.get_bounds().b() == UnifiedHudLayout::current().panel.b());
    viewport(800, 600);
}

TEST_CASE("Panel shell closes through the X button and Escape press only")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel({"One", "Two"});

    panel.send_key(0, false, true);
    panel.send_key(KeyAction::RETURN, true, false);
    CHECK(panel.is_active());
    CHECK_FALSE(panel.tap(panel.content().getlt() + Point<int16_t>(2, 2)));
    CHECK(panel.is_active());
    CHECK(panel.closes == 0);

    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
    CHECK(panel.closes == 1);
    panel.send_key(0, true, true);
    CHECK(panel.closes == 1);

    ProbePanel clicked;
    CHECK(clicked.send_cursor(false, center(clicked.close_area())).state == Cursor::CANCLICK);
    CHECK(clicked.tap(center(clicked.close_area())));
    CHECK_FALSE(clicked.is_active());
    CHECK(clicked.closes == 1);
    viewport(800, 600);
}

TEST_CASE("Panel tabs switch once per press and show hover, pressed, and selected states")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel({"One", "Two", "Three"});
    CHECK(panel.selected_tab() == 0);
    CHECK(panel.tab_selected(0));

    const auto third = center(panel.tab_area(2));
    CHECK(panel.send_cursor(false, third).state == Cursor::CANCLICK);
    CHECK(panel.tab_state(2) == Button::MOUSEOVER);
    CHECK(panel.tab_state(0) == Button::NORMAL);

    ++test_support::cursor_press_id;
    CHECK(panel.send_cursor(true, third).state == Cursor::CLICKING);
    CHECK(panel.tab_state(2) == Button::PRESSED);
    CHECK(panel.send_cursor(true, third).handled);
    CHECK(panel.tab_state(2) == Button::PRESSED);
    CHECK((panel.tab_changes == std::vector<size_t>{2}));
    CHECK(panel.selected_tab() == 2);
    CHECK(panel.tab_selected(2));
    CHECK_FALSE(panel.tab_selected(0));
    panel.send_cursor(false, third);
    CHECK(panel.tab_state(2) == Button::MOUSEOVER);
    CHECK(panel.remove_cursor(false, panel.get_bounds().getrb() + Point<int16_t>(10, 10)) == false);
    CHECK(panel.tab_state(2) == Button::NORMAL);

    // Reselecting, out-of-range tabs, and the gap between tabs change nothing.
    CHECK(panel.tap(third));
    panel.select_tab(3);
    panel.select_tab(99);
    const Point<int16_t> between(static_cast<int16_t>(panel.tab_area(0).r() + 1), center(panel.tab_area(0)).y());
    CHECK_FALSE(panel.tap(between));
    CHECK((panel.tab_changes == std::vector<size_t>{2}));
    CHECK(panel.tap(center(panel.tab_area(1))));
    CHECK((panel.tab_changes == std::vector<size_t>{2, 1}));
    CHECK(panel.is_active());

    ProbePanel tabless;
    tabless.select_tab(0);
    tabless.select_tab(1);
    CHECK(tabless.tab_changes.empty());
    viewport(800, 600);
}

TEST_CASE("Opening a panel closes the open one, and toggling a panel back on reclaims the slot")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel first;
    ProbePanel second;
    CHECK_FALSE(first.is_active());
    CHECK(first.closes == 1);
    CHECK(second.is_active());

    first.toggle_active();
    CHECK(first.is_active());
    CHECK_FALSE(second.is_active());
    CHECK(second.closes == 1);

    // Toggling off is not a close, and reopening finds nothing to close.
    first.toggle_active();
    CHECK_FALSE(first.is_active());
    CHECK(first.closes == 1);
    second.toggle_active();
    CHECK(second.is_active());
    CHECK(first.closes == 1);

    {
        ProbePanel temporary;
        CHECK_FALSE(second.is_active());
        CHECK(second.closes == 2);
    }
    // The destroyed panel must not be closed again.
    ProbePanel after;
    CHECK(after.is_active());
    CHECK(second.closes == 2);
    CHECK(first.closes == 1);
    viewport(800, 600);
}

TEST_CASE("Panel art loads on the first update, not on construction or resize")
{
    test_support::HudFixture hud;
    viewport(568, 320, true);
    ProbePanel panel({"One"});
    panel.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(panel.art_loads == 0);
    panel.update();
    panel.update();
    CHECK(panel.art_loads == 1);

    test_support::rgba_draws.clear();
    test_support::drawn_text.clear();
    panel.draw(1.0f);
    REQUIRE_FALSE(test_support::rgba_draws.empty());
    CHECK(test_support::rgba_draws.front().bounds == panel.get_bounds());
    for (const auto& draw : test_support::rgba_draws)
    {
        CHECK(panel.get_bounds().contains(draw.bounds.getlt()));
        CHECK(panel.get_bounds().contains(draw.bounds.getrb()));
    }
    CHECK((test_support::drawn_text == std::vector<std::string>{"Probe", "One"}));
    viewport(800, 600);
}
