#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/Components/UIStyle.h"
#include "client/IO/UIWindow.h"
#include "client/Graphics/Text.h"
#include "client/Graphics/Texture.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <tuple>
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

    // The UI sizes every device gets: 800x450, 800x500, and 800x600 desktops and a 710x400 phone.
    struct View { double width, height; bool touch; };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 400, false}, {640, 480, false}, {568, 320, true}};

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& rect)
    {
        return rect.l() >= outer.l() && rect.r() <= outer.r() && rect.t() >= outer.t() && rect.b() <= outer.b();
    }

    class ProbePanel : public UIPanel
    {
    public:
        explicit ProbePanel(const std::vector<std::string>& tabs = {}, TabStyle style = UNDERLINE,
            const std::string& title = "Probe")
            : UIPanel(title, tabs, style)
        {
            update_screen(Constants::viewwidth(), Constants::viewheight());
        }

        using UIPanel::content;
        using UIPanel::open;
        using UIPanel::paired_content;
        using UIPanel::place_button;
        using UIPanel::select_tab;
        using UIPanel::selected_tab;
        using UIPanel::set_tab_enabled;
        using UIPanel::set_tab_visible;
        using UIPanel::tab_bounds;

        void add_button(uint16_t id, PanelButton::Shape shape, const std::string& label)
        {
            buttons[id] = std::make_unique<PanelButton>(shape, label);
        }
        PanelButton& button(uint16_t id) { return static_cast<PanelButton&>(*buttons.at(id)); }
        std::vector<uint16_t> pressed_buttons;

        using UIPanel::body;
        using UIPanel::header_actions;
        using UIPanel::panes;
        using UIPanel::set_tab_caption;
        using UIPanel::set_tab_label;

        Rectangle<int16_t> close_area() const { return chrome.at(CLOSE)->bounds(position); }
        Rectangle<int16_t> tab_area(size_t tab) const { return chrome.at(tab + FIRST_TAB)->bounds(position); }
        Button::State tab_state(size_t tab) const { return chrome.at(tab + FIRST_TAB)->get_state(); }
        bool tab_selected(size_t tab) const { return chrome.at(tab + FIRST_TAB)->selected; }
        PanelButton& chevron(bool up) const { return *chrome.at(up ? NAV_UP : NAV_DOWN); }
        const PanelFrame& frame_rects() const { return frame; }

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
        Button::State button_pressed(uint16_t id) override
        {
            pressed_buttons.push_back(id);
            return Button::NORMAL;
        }
    };
}

TEST_CASE("Panels are cards centred in the usable rect with the header, tabs, and body inside")
{
    test_support::HudFixture hud;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        const auto usable = Constants::usable_ui();
        ProbePanel panel({"One", "Two", "Three"});
        // Input still covers the canvas: the backdrop takes what the card does not.
        CHECK(panel.get_bounds() == Constants::screen_ui());

        const auto& frame = panel.frame_rects();
        const auto card = frame.card;
        CHECK(inside(usable, card));
        // 2% of the height above and below, 5% of the width at the sides, centred.
        CHECK(card.height() == usable.height() - 2 * (usable.height() * 2 / 100));
        CHECK(card.width() == std::min(usable.width() - 2 * (usable.width() * 5 / 100), card.height() * 178 / 100));
        CHECK(std::abs((card.l() - usable.l()) - (usable.r() - card.r())) <= 1);
        CHECK(std::abs((card.t() - usable.t()) - (usable.b() - card.b())) <= 1);
        // Header 11.5% of the card height (at least 40 CSS px); Close a header-height square at its right.
        const int header = std::max(card.height() * 115 / 1000, static_cast<int>(Constants::ui_pixels(40)));
        CHECK(frame.header == Rectangle<int16_t>(card.l(), card.r(), card.t(), static_cast<int16_t>(card.t() + header)));
        const auto close = panel.close_area();
        CHECK(close == Rectangle<int16_t>(static_cast<int16_t>(card.r() - header), card.r(), card.t(), frame.header.b()));
        CHECK(frame.title.l() == card.l() + Constants::ui_pixels(16));
        CHECK(frame.title.r() <= close.l());
        // Underline tabs: one equal-width strip across the card under the header.
        CHECK(frame.tabs.t() == frame.header.b());
        CHECK(frame.tabs.height() == Constants::ui_pixels(view.touch ? 44 : 40));
        for (size_t tab = 0; tab < 3; ++tab)
        {
            const auto area = panel.tab_area(tab);
            CHECK(area.t() == frame.tabs.t());
            CHECK(area.b() == frame.tabs.b());
            CHECK(std::abs(area.width() - card.width() / 3) <= 1);
            CHECK(area.l() == (tab == 0 ? card.l() : panel.tab_area(tab - 1).r()));
        }
        CHECK(panel.tab_area(2).r() == card.r());
        CHECK(panel.body() == Rectangle<int16_t>(card.l(), card.r(), frame.tabs.b(), card.b()));
        const int16_t pad = Constants::ui_pixels(12);
        CHECK(panel.content() == Rectangle<int16_t>(static_cast<int16_t>(card.l() + pad),
            static_cast<int16_t>(card.r() - pad), static_cast<int16_t>(frame.tabs.b() + pad),
            static_cast<int16_t>(card.b() - pad)));
        CHECK(frame.nav.width() == 0);
    }
    viewport(800, 600);
}

TEST_CASE("Window frame proportions follow the card, its aspect is capped, and the drawer frame fills usable")
{
    struct Case { double width, height; };
    for (const auto size : {Case{640, 360}, Case{640, 400}, Case{640, 480}, Case{568, 320}, Case{1280, 360},
         Case{3000, 2000}, Case{400, 200}})
    {
        CAPTURE(size.width);
        CAPTURE(size.height);
        viewport(size.width, size.height);
        const auto usable = Constants::usable_ui();
        const double ui_per_css = Constants::ui_per_css();
        const auto css = [&](double value) { return static_cast<int>(std::ceil(value * ui_per_css)); };
        const auto frame = PanelFrame::compute(usable, ui_per_css, true, false, false);
        const auto& card = frame.card;
        CHECK(inside(usable, card));
        CHECK(card.width() * 100 <= card.height() * 178);
        CHECK(frame.header.height() == std::max(card.height() * 115 / 1000, css(40)));
        CHECK(frame.nav.width() == std::max(card.width() * 17 / 100, css(96)));
        CHECK(frame.nav_row == std::max(card.height() * 12 / 100, css(40)));
        CHECK(frame.nav.l() == card.l());
        CHECK(frame.nav.t() == frame.header.b());
        CHECK(frame.nav.b() == card.b());
        CHECK(frame.body == Rectangle<int16_t>(frame.nav.r(), card.r(), frame.header.b(), card.b()));
        CHECK(frame.tabs.width() == 0);

        // Tabs beside navigation start at the navigation's right edge.
        const auto both = PanelFrame::compute(usable, ui_per_css, true, true, true);
        CHECK(both.tabs.l() == both.nav.r());
        CHECK(both.tabs.r() == both.card.r());
        CHECK(both.tabs.height() == css(44));
        CHECK(both.body.t() == both.tabs.b());

        // Without the card the frame fills usable, as the menu drawer needs.
        const auto full = PanelFrame::compute(usable, ui_per_css, false, false, false, false);
        CHECK(full.card == usable);
        CHECK(full.header.t() == usable.t());
        CHECK(full.close.r() == usable.r());
        CHECK(full.body == Rectangle<int16_t>(usable.l(), usable.r(), full.header.b(), usable.b()));
    }
    // A wide screen caps the card at 1.78 times its height, well short of the 90% width.
    viewport(1280, 360);
    const auto usable = Constants::usable_ui();
    const auto wide = PanelFrame::compute(usable, Constants::ui_per_css(), false, false, false);
    CHECK(wide.card.width() == wide.card.height() * 178 / 100);
    CHECK(wide.card.width() < usable.width() * 9 / 10);
    CHECK(std::abs((wide.card.l() - usable.l()) - (usable.r() - wide.card.r())) <= 1);

    // Reference: the 800 x 450 desktop (usable 800 x 440) gets a 720 x 424 card, a 40 CSS px header,
    // 122 px navigation, and 40 CSS px rows.
    viewport(640, 360);
    const auto reference = PanelFrame::compute(Constants::usable_ui(), Constants::ui_per_css(), true, false, false);
    CHECK(reference.card == Rectangle<int16_t>(40, 760, 8, 432));
    CHECK(reference.header.height() == 50);
    CHECK(reference.nav.width() == 122);
    CHECK(reference.nav_row == 50);
    // The 710 x 400 phone (usable 710 x 400 from the canvas top): 640 x 384.
    viewport(568, 320, true);
    CHECK(PanelFrame::compute(Constants::usable_ui(), Constants::ui_per_css(), false, false, true).card ==
        Rectangle<int16_t>(35, 675, -2, 382));
    viewport(800, 600);
}

TEST_CASE("The backdrop dims the usable rect behind the card and claims every press without closing")
{
    test_support::HudFixture hud;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        const auto usable = Constants::usable_ui(), screen = Constants::screen_ui();
        ProbePanel panel({"One"});
        const auto card = panel.frame_rects().card;

        // The dim first (black at 50% over usable), then the card's body.
        test_support::rgba_draws.clear();
        panel.draw(1.0f);
        REQUIRE(test_support::rgba_draws.size() >= 2);
        const auto dim = test_support::rgba_draws[0], body = test_support::rgba_draws[1];
        CHECK(dim.bounds == usable);
        CHECK(dim.color.r() == 0.0f);
        CHECK(dim.color.g() == 0.0f);
        CHECK(dim.color.b() == 0.0f);
        CHECK(dim.color.a() == doctest::Approx(0.5f).epsilon(0.01));
        CHECK(body.bounds == card);
        CHECK(body.color.r() == UIStyle::BODY.r());

        // Above, below, and beside the card, and outside usable: claimed, and nothing closes.
        const int16_t x = center(card).x(), y = center(card).y();
        for (const auto at : {Point<int16_t>(static_cast<int16_t>(card.l() - 2), y),
             Point<int16_t>(static_cast<int16_t>(card.r() + 1), y), Point<int16_t>(x, static_cast<int16_t>(card.t() - 1)),
             Point<int16_t>(x, static_cast<int16_t>(card.b() + 1)), Point<int16_t>(usable.l(), usable.t()),
             Point<int16_t>(x, static_cast<int16_t>(screen.t() + 1))})
        {
            CAPTURE(at.x());
            CAPTURE(at.y());
            CHECK_FALSE(card.contains(at));
            CHECK(panel.send_cursor(false, at).handled);
            CHECK(panel.tap(at));
            CHECK(panel.is_active());
        }
        CHECK(panel.closes == 0);
        CHECK(panel.tab_changes.empty());
        // Empty card body stays unclaimed, as before.
        CHECK_FALSE(panel.tap(center(panel.body())));

        // Escape and Close still close.
        panel.send_key(0, true, true);
        CHECK(panel.closes == 1);
        panel.toggle_active();
        CHECK(panel.tap(center(panel.close_area())));
        CHECK(panel.closes == 2);
        CHECK_FALSE(panel.is_active());
    }
    viewport(800, 600);
}

TEST_CASE("Typography roles draw labels at their glyph size, shrink to fit their rect, and align")
{
    test_support::HudFixture hud;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        // The double's text is 6 px per character with a 12 px glyph box: "Character" is 54 wide.
        const Text label(Text::A13B, Text::LEFT, Text::WHITE, "Character");
        const Rectangle<int16_t> wide(10, 410, 0, 60), narrow(0, 30, 0, 60);
        for (const double role : {TypeRole::TITLE, TypeRole::NAV, TypeRole::BUTTON, TypeRole::TAB})
        {
            CAPTURE(role);
            const float scale = TypeRole::scale(label, role);
            CHECK(scale * 12 == doctest::Approx(Constants::ui_pixels(role)));
            for (const auto align : {Text::LEFT, Text::CENTER, Text::RIGHT})
            {
                test_support::HudFixture::reset();
                TypeRole::draw(label, wide, role, align);
                REQUIRE(test_support::text_scales.size() == 1);
                CHECK(test_support::text_scales[0] == doctest::Approx(scale));
                const auto at = test_support::text_positions[0];
                const float drawn = 54 * scale;
                CHECK(std::abs(at.x() - (align == Text::LEFT ? 10 : align == Text::CENTER ? 210 - drawn / 2 :
                    410 - drawn)) <= 1);
                CHECK(std::abs(at.y() + 6 * scale - 30) <= 1);
            }
            // Too long for the rect: drawn smaller, never wider than the rect.
            test_support::HudFixture::reset();
            TypeRole::draw(label, narrow, role, Text::LEFT);
            REQUIRE(test_support::text_scales.size() == 1);
            CHECK(test_support::text_scales[0] < scale);
            CHECK(54 * test_support::text_scales[0] <= narrow.width() + 0.01f);
            CHECK(test_support::text_positions[0].x() >= narrow.l());
        }
        CHECK(TypeRole::scale(label, TypeRole::TITLE) > TypeRole::scale(label, TypeRole::BUTTON));
        // Nothing draws in an empty rect or for empty text.
        test_support::HudFixture::reset();
        TypeRole::draw(label, {}, TypeRole::TITLE, Text::LEFT);
        TypeRole::draw(Text(Text::A13B, Text::LEFT, Text::WHITE, ""), wide, TypeRole::TITLE, Text::LEFT);
        CHECK(test_support::drawn_text.empty());
    }
    viewport(800, 600);
}

TEST_CASE("Titles, buttons, and tabs use the roles, long titles shorten, and labels fit their controls")
{
    test_support::HudFixture hud;
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.height);
        viewport(view.width, view.height, view.touch);
        ProbePanel panel({"Equip"});
        const auto& frame = panel.frame_rects();
        test_support::HudFixture::reset();
        panel.draw(1.0f);
        REQUIRE((test_support::drawn_text == std::vector<std::string>{"Probe", "Equip"}));
        CHECK(test_support::text_scales[0] * 12 == doctest::Approx(Constants::ui_pixels(TypeRole::TITLE)));
        CHECK(test_support::text_scales[1] * 12 == doctest::Approx(Constants::ui_pixels(TypeRole::TAB)));
        // The title sits left in the header, its glyph box centred on it.
        CHECK(test_support::text_positions[0].x() == frame.title.l());
        CHECK(std::abs(test_support::text_positions[0].y() + 6 * test_support::text_scales[0] -
            frame.header.get_vertical().center()) <= 1);
        // Header actions start after the drawn title.
        CHECK(panel.header_actions().l() >= frame.title.l() + 30 * test_support::text_scales[0]);

        ProbePanel long_title({}, UIPanel::UNDERLINE, std::string(200, 'T'));
        const auto& title_box = long_title.frame_rects().title;
        test_support::HudFixture::reset();
        long_title.draw(1.0f);
        REQUIRE_FALSE(test_support::drawn_text.empty());
        const auto& shown = test_support::drawn_text[0];
        CHECK(shown.size() < 200);
        CHECK(shown.compare(shown.size() - 3, 3, "...") == 0);
        CHECK(test_support::text_positions[0].x() + static_cast<float>(shown.size() * 6) *
            test_support::text_scales[0] <= title_box.r() + 1);
        CHECK(long_title.header_actions().r() <= long_title.close_area().l());

        // A button's natural width fits its scaled label; a narrow button shrinks the label to its face.
        PanelButton button(PanelButton::BUTTON, std::string(40, 'W'));
        const float scale = TypeRole::scale(Text(Text::A13B, Text::LEFT, Text::WHITE, "W"), TypeRole::BUTTON);
        CHECK(button.label_width() == static_cast<int16_t>(std::ceil(240 * scale)));
        CHECK(button.natural_width() == button.label_width() + 2 * Constants::ui_pixels(16));
        button.set_area({0, 60, 0, Constants::ui_pixels(44)});
        test_support::HudFixture::reset();
        button.draw({});
        REQUIRE(test_support::text_scales.size() == 1);
        CHECK(240 * test_support::text_scales[0] <= 60.01f);
        CHECK(test_support::text_positions[0].x() >= 0);
    }
    viewport(800, 600);
}

TEST_CASE("Panes split the body by percent and the header actions sit between the title and Close")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel;
    const auto body = panel.body();
    const auto two = panel.panes({55, 45});
    REQUIRE(two.size() == 2);
    CHECK(two[0].l() == body.l());
    CHECK(two[0].width() == body.width() * 55 / 100);
    CHECK(two[1].l() == two[0].r());
    CHECK(two[1].r() == body.r());
    const auto three = panel.panes({25, 40, 35});
    REQUIRE(three.size() == 3);
    CHECK(three[2].r() == body.r());
    CHECK(three[1].l() == three[0].r());
    for (const auto& pane : three)
    {
        CHECK(pane.t() == body.t());
        CHECK(pane.b() == body.b());
    }
    CHECK(panel.panes({}).empty());
    CHECK(panel.panes({100}).front() == body);

    const auto actions = panel.header_actions();
    CHECK(actions.r() == panel.close_area().l());
    CHECK(actions.l() > panel.frame_rects().title.l());
    CHECK(actions.t() == panel.frame_rects().header.t());
    CHECK(actions.b() == panel.frame_rects().header.b());
    viewport(800, 600);
}

TEST_CASE("Navigation tabs are left rows, and overflow adds chevrons that scroll one row and stop at the ends")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel({"Beginner", "1st", "2nd"}, UIPanel::NAVIGATION);
    const auto& frame = panel.frame_rects();
    REQUIRE(frame.nav.width() > 0);
    CHECK(frame.tabs.width() == 0);
    CHECK(panel.body().l() == frame.nav.r());
    for (size_t tab = 0; tab < 3; ++tab)
    {
        const auto row = panel.tab_area(tab);
        CHECK(row.l() == frame.nav.l());
        CHECK(row.r() == frame.nav.r());
        CHECK(row.height() == frame.nav_row);
        CHECK(row.t() == frame.nav.t() + static_cast<int>(tab) * frame.nav_row);
    }
    CHECK_FALSE(panel.chevron(true).is_visible());
    CHECK_FALSE(panel.chevron(false).is_visible());

    // Locked rows stay drawn but ignore presses.
    panel.set_tab_enabled(2, false);
    CHECK(panel.tap(center(panel.tab_area(2))));
    CHECK(panel.selected_tab() == 0);
    CHECK(panel.tap(center(panel.tab_area(1))));
    CHECK(panel.selected_tab() == 1);
    test_support::rgba_draws.clear();
    test_support::drawn_text.clear();
    panel.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "2nd") == 1);

    std::vector<std::string> many;
    for (int i = 0; i < 12; ++i) many.push_back("Row " + std::to_string(i));
    ProbePanel crowded(many, UIPanel::NAVIGATION);
    REQUIRE(crowded.chevron(true).is_visible());
    REQUIRE(crowded.chevron(false).is_visible());
    CHECK(crowded.chevron(true).get_state() == Button::DISABLED);
    CHECK(crowded.tab_bounds(0).t() > crowded.frame_rects().nav.t());
    const auto last_visible = [&]() {
        size_t last = 0;
        for (size_t i = 0; i < many.size(); ++i)
            if (crowded.tab_bounds(i).width() > 0) last = i;
        return last;
    };
    const size_t shown = last_visible() + 1;
    CHECK(shown < many.size());
    CHECK(crowded.tab_bounds(shown).width() == 0);
    for (size_t i = 0; i < shown; ++i)
        CHECK(crowded.tab_bounds(i).b() <= crowded.chevron(false).bounds(crowded.get_bounds().getlt()).t());

    const auto down = center(crowded.chevron(false).bounds(crowded.get_bounds().getlt()));
    CHECK(crowded.tap(down));
    CHECK(crowded.tab_bounds(0).width() == 0);
    CHECK(crowded.tab_bounds(shown).width() > 0);
    CHECK(crowded.chevron(true).get_state() != Button::DISABLED);
    for (int i = 0; i < 20; ++i) crowded.tap(down);
    CHECK(last_visible() == many.size() - 1);
    CHECK(crowded.chevron(false).get_state() == Button::DISABLED);
    const auto up = center(crowded.chevron(true).bounds(crowded.get_bounds().getlt()));
    for (int i = 0; i < 20; ++i) crowded.tap(up);
    CHECK(crowded.tab_bounds(0).width() > 0);
    CHECK(crowded.selected_tab() == 0);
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
    CHECK(panel.get_bounds() == Constants::screen_ui());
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

    // Reselecting, out-of-range tabs, and the body below the strip change nothing.
    CHECK(panel.tap(third));
    panel.select_tab(3);
    panel.select_tab(99);
    const Point<int16_t> below(center(panel.tab_area(0)).x(), static_cast<int16_t>(panel.tab_area(0).b() + 4));
    CHECK_FALSE(panel.tap(below));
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
    CHECK(test_support::rgba_draws.front().bounds == Constants::usable_ui());
    for (const auto& draw : test_support::rgba_draws)
    {
        CHECK(panel.get_bounds().contains(draw.bounds.getlt()));
        CHECK(panel.get_bounds().contains(draw.bounds.getrb()));
    }
    CHECK((test_support::drawn_text == std::vector<std::string>{"Probe", "One"}));
    // The close button is the bare code-drawn X glyph, 20 CSS px, centred in its header-height box.
    const auto glyph = UIIcons::centered_square(panel.close_area(), Constants::ui_pixels(20));
    CHECK(std::any_of(test_support::rgba_draws.begin(), test_support::rgba_draws.end(),
        [&](const auto& draw) { return draw.bounds == glyph && draw.width == glyph.width(); }));
    viewport(800, 600);
}

TEST_CASE("Hidden tabs leave the strip and disabled tabs ignore presses")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel({"One", "Two", "Three"});
    const auto second = panel.tab_bounds(1), third = panel.tab_bounds(2);
    CHECK(third == panel.tab_area(2));
    CHECK(panel.tab_bounds(3) == Rectangle<int16_t>());

    // The remaining tabs split the strip evenly.
    panel.set_tab_visible(1, false);
    CHECK(panel.tab_bounds(1) == Rectangle<int16_t>());
    CHECK(panel.tab_bounds(2).l() == panel.tab_bounds(0).r());
    CHECK(panel.tab_bounds(2).r() == third.r());
    CHECK(panel.tab_bounds(2).l() < second.r());
    CHECK(std::abs(panel.tab_bounds(0).width() - panel.tab_bounds(2).width()) <= 1);
    CHECK(panel.tab_changes.empty());
    test_support::drawn_text.clear();
    panel.draw(1.0f);
    CHECK((test_support::drawn_text == std::vector<std::string>{"Probe", "One", "Three"}));

    // A disabled tab still draws but neither hovers nor switches.
    panel.set_tab_enabled(2, false);
    panel.tab_changes.clear();
    const auto disabled = center(panel.tab_bounds(2));
    CHECK(panel.send_cursor(false, disabled).handled);
    CHECK(panel.tab_state(2) == Button::DISABLED);
    CHECK(panel.tap(disabled));
    CHECK(panel.tab_changes.empty());
    CHECK(panel.tab_state(2) == Button::DISABLED);
    panel.set_tab_enabled(2, true);
    CHECK(panel.tap(disabled));
    CHECK((panel.tab_changes == std::vector<size_t>{2}));

    // Showing the tab again restores the original strip; hiding every tab removes the row.
    panel.set_tab_visible(1, true);
    CHECK(panel.tab_bounds(1) == panel.tab_area(1));
    const auto with_tabs = panel.content().t();
    for (size_t tab = 0; tab < 3; ++tab)
        panel.set_tab_visible(tab, false);
    CHECK(panel.content().t() < with_tabs);
    CHECK(panel.layouts >= 5);
    viewport(800, 600);
}

TEST_CASE("Panel buttons place from screen rectangles, in rows, and by shape")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel;
    panel.add_button(0, PanelButton::BUTTON, "Buy");
    panel.add_button(1, PanelButton::BUTTON, "Recharge");
    panel.add_button(2, PanelButton::ROUND, "Go");
    const auto content = panel.content();
    const Rectangle<int16_t> screen(content.l(), static_cast<int16_t>(content.l() + 100), content.t(),
        static_cast<int16_t>(content.t() + 44));
    panel.place_button(2, screen);
    CHECK(panel.button(2).bounds(panel.get_bounds().getlt()) == screen);

    // Rows run right to left at label widths, or split evenly when filled.
    const Rectangle<int16_t> row(10, 410, 100, 144);
    const int16_t left = PanelButton::place_row({&panel.button(0), &panel.button(1)}, row);
    const auto buy = panel.button(0).bounds({}), recharge = panel.button(1).bounds({});
    CHECK(buy.r() == row.r());
    CHECK(buy.width() == panel.button(0).natural_width());
    CHECK(buy.width() >= Constants::ui_pixels(44));
    CHECK(recharge.width() == panel.button(1).natural_width());
    CHECK(recharge.r() < buy.l());
    CHECK(left == recharge.l());
    CHECK(buy.height() == row.height());

    PanelButton::place_row({&panel.button(0), &panel.button(1)}, row, true);
    CHECK(std::abs(panel.button(0).bounds({}).width() - panel.button(1).bounds({}).width()) <= 1);
    CHECK(panel.button(1).bounds({}).l() == row.l());

    const Rectangle<int16_t> tight(10, 70, 100, 144);
    PanelButton::place_row({&panel.button(0), &panel.button(1)}, tight);
    CHECK(std::abs(panel.button(0).bounds({}).width() - panel.button(1).bounds({}).width()) <= 1);
    CHECK(panel.button(1).bounds({}).l() == tight.l());
    CHECK(panel.button(1).bounds({}).r() < panel.button(0).bounds({}).l());
    CHECK(PanelButton::place_row({}, row) == row.r());

    // ROUND draws its label below the circle; set_label and set_enabled keep the button usable.
    panel.button(2).set_label("Hi");
    test_support::drawn_text.clear();
    test_support::text_positions.clear();
    panel.button(2).draw(panel.get_bounds().getlt());
    REQUIRE((test_support::drawn_text == std::vector<std::string>{"Hi"}));
    CHECK(screen.contains(test_support::text_positions.front()));
    CHECK(test_support::text_positions.front().y() < screen.b() - 12);

    auto& buy_button = panel.button(0);
    buy_button.set_state(Button::MOUSEOVER);
    buy_button.set_enabled(true);
    CHECK(buy_button.get_state() == Button::MOUSEOVER);
    buy_button.set_enabled(false);
    CHECK(buy_button.get_state() == Button::DISABLED);
    buy_button.set_enabled(true);
    CHECK(buy_button.get_state() == Button::NORMAL);
    viewport(800, 600);
}

TEST_CASE("Paired content splits side by side or stacks, and open claims the panel slot")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    ProbePanel panel;
    const auto content = panel.content();
    auto views = panel.paired_content(Constants::ui_pixels(220));
    CHECK(views[0].l() == content.l());
    CHECK(views[1].r() == content.r());
    CHECK(views[0].r() < views[1].l());
    CHECK(views[0].t() == views[1].t());
    CHECK(std::abs(views[0].width() - views[1].width()) <= 1);

    views = panel.paired_content(content.width());
    CHECK(views[0].b() < views[1].t());
    CHECK(views[0].l() == views[1].l());
    CHECK(views[0].t() == content.t());
    CHECK(views[1].b() == content.b());

    ProbePanel other;
    CHECK_FALSE(panel.is_active());
    panel.open();
    CHECK(panel.is_active());
    CHECK_FALSE(other.is_active());
    CHECK(other.closes == 1);
    panel.open();
    CHECK(panel.closes == 1);
    viewport(800, 600);
}

namespace
{
    bool same_rgb(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b();
    }

    // Bounds of every draw in color; empty when nothing matches.
    Rectangle<int16_t> extent_of(const Color& color)
    {
        Rectangle<int16_t> found;
        bool any = false;
        for (const auto& draw : test_support::rgba_draws)
        {
            if (!same_rgb(draw.color, color)) continue;
            found = any ? Rectangle<int16_t>(std::min(found.l(), draw.bounds.l()), std::max(found.r(), draw.bounds.r()),
                std::min(found.t(), draw.bounds.t()), std::max(found.b(), draw.bounds.b())) : draw.bounds;
            any = true;
        }
        return found;
    }

    void draw_alone(const PanelButton& button)
    {
        test_support::rgba_draws.clear();
        test_support::drawn_text.clear();
        test_support::text_positions.clear();
        test_support::text_scales.clear();
        button.draw({});
    }
}

TEST_CASE("Buttons draw variant fills, a 2 px darker bottom edge, hover, press, disabled, and a centred label")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    const Rectangle<int16_t> area(100, 300, 50, 94);
    const int16_t height = Constants::ui_pixels(34), edge = Constants::ui_pixels(2);
    const int16_t top = 50 + (44 - height) / 2;
    for (const auto& style : {std::tuple{PanelButton::PRIMARY, UIStyle::ORANGE, UIStyle::ORANGE_EDGE},
         std::tuple{PanelButton::SECONDARY, UIStyle::STEEL, UIStyle::STEEL_EDGE}})
    {
        const auto variant = std::get<0>(style);
        const Color fill = std::get<1>(style), shade = std::get<2>(style);
        CAPTURE(variant);
        PanelButton button(PanelButton::BUTTON, "Use", variant);
        button.set_area(area);
        draw_alone(button);
        // The face is 34 CSS px tall, centred in the 44 px target; the edge fills its bottom 2 px.
        CHECK(extent_of(shade) == Rectangle<int16_t>(100, 300, top, static_cast<int16_t>(top + height)));
        CHECK(extent_of(fill) == Rectangle<int16_t>(100, 300, top, static_cast<int16_t>(top + height - edge)));
        REQUIRE((test_support::drawn_text == std::vector<std::string>{"Use"}));
        // The Button role: a 12 CSS px glyph box centred on the face above the edge.
        const float scale = test_support::text_scales.front();
        CHECK(scale * 12 == doctest::Approx(Constants::ui_pixels(12)));
        const auto at = test_support::text_positions.front();
        CHECK(std::abs(at.x() + 9 * scale - 200) <= 1);
        CHECK(std::abs(at.y() + 6 * scale - (top + (height - edge) / 2.0f)) <= 1);

        button.set_state(Button::MOUSEOVER);
        draw_alone(button);
        CHECK(extent_of(UIStyle::shade(fill, 0.06f)).height() == height - edge);
        CHECK(extent_of(fill).width() == 0);

        // Pressed: darker, no edge, one pixel lower.
        button.set_state(Button::PRESSED);
        draw_alone(button);
        CHECK(extent_of(shade).width() == 0);
        CHECK(extent_of(UIStyle::shade(fill, -0.10f)) ==
            Rectangle<int16_t>(100, 300, static_cast<int16_t>(top + 1), static_cast<int16_t>(top + 1 + height)));
        CHECK(test_support::text_positions.front().y() == at.y() + 1);

        button.set_enabled(false);
        draw_alone(button);
        CHECK(extent_of(UIStyle::DISABLED).height() == height);
        CHECK(extent_of(shade).width() == 0);
        CHECK(extent_of(fill).width() == 0);
    }

    PanelButton tertiary(PanelButton::BUTTON, "Back", PanelButton::TERTIARY);
    tertiary.set_area(area);
    draw_alone(tertiary);
    CHECK(extent_of(UIStyle::SLATE).height() == height - edge);
    CHECK(tertiary.natural_width() == Constants::ui_pixels(96));

    // Touch raises the face to 44 CSS px.
    viewport(1280, 720, true);
    PanelButton touch(PanelButton::BUTTON, "OK");
    touch.set_area({0, 120, 0, Constants::ui_pixels(44)});
    draw_alone(touch);
    CHECK(extent_of(UIStyle::ORANGE_EDGE).height() == Constants::ui_pixels(44));
    viewport(800, 600);
}

TEST_CASE("Round buttons, toggles, underline tabs, and navigation rows draw their states")
{
    test_support::HudFixture hud;
    viewport(1280, 720);
    PanelButton round(PanelButton::ROUND);
    round.set_glyph(UIIcons::Glyph::PLUS);
    round.set_area({0, 44, 0, 44});
    draw_alone(round);
    const auto circle = UIIcons::centered_square({0, 44, 0, 44}, Constants::ui_pixels(28));
    const auto steel = extent_of(UIStyle::STEEL);
    CHECK(steel.l() == circle.l());
    CHECK(steel.t() == circle.t());
    CHECK(steel.r() == circle.r());
    CHECK(steel.b() == circle.b());
    CHECK(extent_of(UIStyle::STEEL) == circle);
    CHECK(extent_of(Color::WHITE) == UIIcons::glyph_bounds(circle, 55));
    round.set_enabled(false);
    draw_alone(round);
    CHECK(extent_of(UIStyle::DISABLED) == circle);

    PanelButton toggle(PanelButton::TOGGLE);
    toggle.set_area({0, 100, 0, 44});
    draw_alone(toggle);
    const auto track = extent_of(Color(0xA0A4AAFFu));
    CHECK(track.width() == Constants::ui_pixels(52));
    CHECK(track.height() == Constants::ui_pixels(28));
    const auto knob_off = extent_of(Color::WHITE);
    CHECK(knob_off.l() < track.get_horizontal().center());
    toggle.set_selected(true);
    draw_alone(toggle);
    CHECK(extent_of(UIStyle::STEEL) == track);
    CHECK(extent_of(Color::WHITE).l() > track.get_horizontal().center());

    PanelButton tab(PanelButton::TAB, "Use");
    tab.set_area({0, 120, 0, 40});
    tab.set_caption("12");
    draw_alone(tab);
    CHECK((test_support::drawn_text == std::vector<std::string>{"Use", "12"}));
    CHECK(extent_of(UIStyle::ORANGE).width() == 0);
    // The count follows the label rather than the tab's far edge, its glyph box bottom on the label's.
    const float tab_scale = test_support::text_scales[0];
    CHECK(tab_scale * 12 == doctest::Approx(Constants::ui_pixels(TypeRole::TAB)));
    CHECK(test_support::text_positions[1].x() >= test_support::text_positions[0].x() + 18 * tab_scale);
    CHECK(test_support::text_positions[1].x() + 12 <= 120);
    CHECK(std::abs(test_support::text_positions[1].y() + 12 - (test_support::text_positions[0].y() + 12 * tab_scale)) <= 1);
    tab.set_selected(true);
    draw_alone(tab);
    const auto underline = extent_of(UIStyle::ORANGE);
    CHECK(underline.b() == 40);
    CHECK(underline.height() == Constants::ui_pixels(3));

    PanelButton row(PanelButton::NAV, "2nd");
    row.set_area({0, 128, 0, 75});
    draw_alone(row);
    CHECK(test_support::rgba_draws.empty());
    row.set_selected(true);
    draw_alone(row);
    CHECK(extent_of(UIStyle::ORANGE) == Rectangle<int16_t>(0, 128, 0, 75));
    row.set_selected(false);
    row.set_enabled(false);
    draw_alone(row);
    // Locked: the lock glyph sits left of the label, both centred together and readable on NAV.
    REQUIRE((test_support::drawn_text == std::vector<std::string>{"2nd"}));
    const auto lock = extent_of(UIStyle::NAV_TEXT);
    CHECK(lock.width() == Constants::ui_pixels(15));
    CHECK(lock.r() < test_support::text_positions.front().x());
    CHECK(test_support::text_scales.front() * 12 == doctest::Approx(Constants::ui_pixels(TypeRole::NAV)));

    // The unlock level is a caption line above the lock and label, the pair centred in the row.
    row.set_caption("Lv. 30");
    draw_alone(row);
    REQUIRE((test_support::drawn_text == std::vector<std::string>{"Lv. 30", "2nd"}));
    const auto caption = test_support::text_positions[0], name = test_support::text_positions[1];
    CHECK(caption.x() == (128 - 36) / 2);
    CHECK(caption.y() + 12 <= name.y());
    CHECK(caption.y() > 0);
    CHECK(name.y() + 12 * test_support::text_scales[1] < 75);
    CHECK(std::abs((caption.y() + name.y() + 12 * test_support::text_scales[1]) / 2.0f - 37.5f) <= 1);
    const auto caption_lock = extent_of(UIStyle::NAV_TEXT);
    CHECK(std::abs(caption_lock.get_vertical().center() - (name.y() + 6 * test_support::text_scales[1])) <= 1);
    CHECK(caption_lock.r() < name.x());

    // Nothing draws without an area.
    PanelButton unplaced(PanelButton::BUTTON, "Hidden");
    draw_alone(unplaced);
    CHECK(test_support::rgba_draws.empty());
    CHECK(test_support::drawn_text.empty());
    viewport(800, 600);
}

TEST_CASE("Tab captions show counts and dialogs centre a card over a backdrop with footer buttons")
{
    test_support::HudFixture hud;
    for (const auto size : {std::pair{568.0, 320.0}, std::pair{1280.0, 720.0}, std::pair{1920.0, 1080.0}})
    {
        CAPTURE(size.first);
        viewport(size.first, size.second, size.first == 568);
        const auto usable = Constants::usable_ui();
        const double ui_per_css = Constants::viewwidth() / Constants::csswidth();
        const auto frame = DialogFrame::compute(usable, ui_per_css, Constants::ui_pixels(120), size.first == 568);
        CHECK(frame.card.width() == std::min<int>(usable.width() * 8 / 10, std::ceil(720 * ui_per_css)));
        CHECK(std::abs((frame.card.l() - usable.l()) - (usable.r() - frame.card.r())) <= 1);
        CHECK(std::abs((frame.card.t() - usable.t()) - (usable.b() - frame.card.b())) <= 1);
        CHECK(frame.header.height() == static_cast<int>(std::ceil(56 * ui_per_css)));
        CHECK(frame.close.r() == frame.card.r());
        CHECK(frame.close.width() == frame.header.height());
        CHECK(frame.body.t() == frame.header.b());
        CHECK(frame.footer.t() > frame.body.b());
        CHECK(frame.footer.b() < frame.card.b());

        PanelButton primary(PanelButton::BUTTON, "Drop");
        PanelButton secondary(PanelButton::BUTTON, "Cancel", PanelButton::SECONDARY);
        frame.place_buttons(primary, nullptr, {});
        CHECK(std::abs(primary.bounds({}).get_horizontal().center() - frame.footer.get_horizontal().center()) <= 1);
        frame.place_buttons(primary, &secondary, {});
        CHECK(secondary.bounds({}).r() < primary.bounds({}).l());
        CHECK(secondary.bounds({}).l() >= frame.footer.l());
        CHECK(primary.bounds({}).r() <= frame.footer.r());

        test_support::rgba_draws.clear();
        test_support::drawn_text.clear();
        frame.draw(usable, Text(Text::A13B, Text::LEFT, Text::WHITE, "Drop item"));
        REQUIRE_FALSE(test_support::rgba_draws.empty());
        CHECK(test_support::rgba_draws.front().bounds == usable);
        CHECK(same_rgb(test_support::rgba_draws.front().color, UIStyle::BACKDROP));
        CHECK((test_support::drawn_text == std::vector<std::string>{"Drop item"}));
    }
    // A body taller than the screen is clamped so the card fits.
    const auto usable = Constants::usable_ui();
    const auto huge = DialogFrame::compute(usable, Constants::viewwidth() / Constants::csswidth(), 30000, false);
    CHECK(huge.card.t() >= usable.t());
    CHECK(huge.card.b() <= usable.b());

    viewport(1280, 720);
    ProbePanel panel({"Equip", "Use"});
    panel.set_tab_caption(1, "24");
    panel.set_tab_caption(9, "ignored");
    test_support::drawn_text.clear();
    panel.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "24") == 1);
    viewport(800, 600);
}
