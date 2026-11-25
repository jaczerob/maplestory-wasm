#include "support/assets.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Audio/Audio.h"
#include "client/Gameplay/CashShop.h"
#include "client/Graphics/GraphicsGL.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/ShopLayout.h"
#include "client/IO/UITypes/UICashShopDialog.h"
#include "nlnx/nx.hpp"

#include <array>
#include <cstdlib>
#include <utility>
#include <vector>

namespace
{
    using namespace jrc;

    class DialogProbe : public UICashShopDialog
    {
    public:
        using UICashShopDialog::UICashShopDialog;
        bool active_state() const { return active; }
        jrc::Rectangle<int16_t> button_bounds(uint16_t id) const { return buttons.at(id)->bounds(position); }
        jrc::Rectangle<int16_t> touch_bounds(uint16_t id) const { return buttons.at(id)->touch_bounds(position); }
    };
}

namespace jrc
{
    GraphicsGL::GraphicsGL() : locked(false) {}
    Text::Layout GraphicsGL::createlayout(const std::string&, Text::Font, Text::Alignment, int16_t, bool) { return {}; }
    void GraphicsGL::drawtext(const DrawArgument&, const std::string&, const Text::Layout&, Text::Font,
        Text::Color, Text::Background, const Range<int16_t>*) {}
    void GraphicsGL::drawrectangle(int16_t, int16_t, int16_t, int16_t, float, float, float, float) {}
    UI::UI() : cursor_press_id(1), enabled(true), quitted(false) {}
    uint64_t UI::get_cursor_press_id() const { return cursor_press_id; }
    void UI::focus_textfield(Textfield*) {}
    void UI::blur_textfield(Textfield*) {}
    void UI::remove_textfield() {}
    Keyboard::Keyboard() {}
    Cursor::Cursor() : state(IDLE), hide_counter(0) {}
    ScrollingNotice::ScrollingNotice() : active(false) {}
    Sound::Sound(Name) : id(0) {}
    void Sound::play() const {}
    int32_t CashShop::balance(int32_t) const { return 0; }
}

TEST_CASE("Cash shop and MTS keep authored geometry centered in the viewport")
{
    test_support::NxFile classic("UI_83.nx");
    using namespace jrc;
    const std::pair<int16_t, int16_t> viewports[] = {{800, 600}, {1280, 720}, {1707, 779}};
    const auto card = classic.root()["CashShop.img"]["CSList"]["Base"].get_bitmap();
    const Point<int16_t> card_size{static_cast<int16_t>(card.width()), static_cast<int16_t>(card.height())};

    for (const auto [width, height] : viewports)
    {
        const auto panel = ShopLayout::panel_position(width, height);
        CHECK(std::abs(2 * panel.x() + ShopLayout::WIDTH - width) <= 1);
        CHECK(std::abs(2 * (panel.y() + Constants::VIEWYOFFSET) + ShopLayout::HEIGHT - height) <= 1);
        CHECK(panel.y() >= -Constants::VIEWYOFFSET);
        CHECK(panel.x() + ShopLayout::WIDTH <= width);
        CHECK(panel.y() + ShopLayout::HEIGHT <= height);
        std::array<bool, 10> populated{};
        populated.fill(true);
        std::array<jrc::Rectangle<int16_t>, 10> bounds;
        for (size_t i = 0; i < bounds.size(); ++i)
        {
            bounds[i] = ShopLayout::card_bounds(i, card_size);
            CHECK(bounds[i].l() >= 0);
            CHECK(bounds[i].t() >= 0);
            CHECK(bounds[i].r() <= ShopLayout::WIDTH);
            CHECK(bounds[i].b() <= ShopLayout::HEIGHT);
            CHECK(ShopLayout::card_at({static_cast<int16_t>(bounds[i].l() + 10),
                static_cast<int16_t>(bounds[i].t() + 10)}, card_size,
                [&populated](size_t index) { return populated[index]; }) == static_cast<int>(i));
        }

        const auto gap = Point<int16_t>(static_cast<int16_t>((bounds[0].r() + bounds[1].l()) / 2),
                                        static_cast<int16_t>(bounds[0].t() + 10));
        CHECK(ShopLayout::card_at(gap, card_size,
            [&populated](size_t index) { return populated[index]; }) == -1);
        CHECK(ShopLayout::card_at({bounds[0].r(), static_cast<int16_t>(bounds[0].t() + 10)},
            card_size, [&populated](size_t index) { return populated[index]; }) == -1);
        CHECK(ShopLayout::card_at({static_cast<int16_t>(bounds[0].l() + 10), bounds[0].b()},
            card_size, [&populated](size_t index) { return populated[index]; }) == -1);
        const auto row_gap = Point<int16_t>(static_cast<int16_t>(bounds[0].l() + 10),
            static_cast<int16_t>((bounds[0].b() + bounds[2].t()) / 2));
        CHECK(ShopLayout::card_at(row_gap, card_size,
            [&populated](size_t index) { return populated[index]; }) == -1);
        populated.fill(false);
        CHECK(ShopLayout::card_at({static_cast<int16_t>(bounds[0].l() + 10),
            static_cast<int16_t>(bounds[0].t() + 10)}, card_size,
            [&populated](size_t index) { return populated[index]; }) == -1);
        CHECK(ShopLayout::card_at({275, 98}, card_size,
            [&populated](size_t index) { return populated[index]; }) == -1);

        populated.fill(true);
        CHECK(ShopLayout::bestseller_at(ShopLayout::bestseller_position(4) + Point<int16_t>(10, 10),
            [&populated](size_t index) { return populated[index]; }) == 4);
        CHECK(ShopLayout::bestseller_at(ShopLayout::bestseller_position(4) + Point<int16_t>(10, 64),
            [&populated](size_t index) { return populated[index]; }) == -1);
        CHECK(ShopLayout::bestseller_at({689, 436},
            [&populated](size_t index) { return populated[index]; }) == -1);
        populated.fill(false);
        CHECK(ShopLayout::bestseller_at(ShopLayout::bestseller_position(0),
            [&populated](size_t index) { return populated[index]; }) == -1);

        const int16_t action_y = 506;
        CHECK(ShopLayout::card_bounds(9, card_size).b() < action_y);
        CHECK(bounds[1].r() <= 690);
        CHECK(ShopLayout::mts_row_y(15) + 23 < 554);
    }
}

TEST_CASE("Cash shop modal recenters on resize and keeps a dragged position")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    using namespace jrc;
    Constants::set_viewsize(800, 600);

    int submissions = 0;
    DialogProbe dialog("Confirm Purchase", "Test resize behavior.", {}, true,
        [&submissions](const std::vector<std::string>&, int32_t) { ++submissions; return true; });
    auto bounds = dialog.get_bounds();
    CHECK(std::abs(2 * bounds.l() + bounds.width() - Constants::viewwidth()) <= 1);
    CHECK(std::abs(2 * bounds.t() + bounds.height() - Constants::viewheight()) <= 1);

    Constants::set_viewsize(1200, 800);
    dialog.update_screen(1200, 800);
    bounds = dialog.get_bounds();
    CHECK(std::abs(2 * bounds.l() + bounds.width() - 1200) <= 1);
    CHECK(std::abs(2 * bounds.t() + bounds.height() - 800) <= 1);
    for (uint16_t id = 0; id <= 4; ++id)
    {
        const auto button = dialog.button_bounds(id);
        CHECK(button.l() >= bounds.l());
        CHECK(button.t() >= bounds.t());
        CHECK(button.r() <= bounds.r());
        CHECK(button.b() <= bounds.b());
    }

    test_support::draws.clear();
    dialog.draw(1.0f);
    REQUIRE(!test_support::draws.empty());
    for (const auto& draw : test_support::draws)
    {
        CHECK(draw.bounds.l() >= bounds.l());
        CHECK(draw.bounds.t() >= bounds.t());
        CHECK(draw.bounds.r() <= bounds.r());
        CHECK(draw.bounds.b() <= bounds.b());
    }

    const Point<int16_t> start = Point<int16_t>(bounds.l() + 5, bounds.t() + 5);
    CHECK(dialog.send_cursor(true, start).handled);
    CHECK(dialog.send_cursor(false, start + Point<int16_t>(40, 25)).handled);
    const auto dragged = dialog.get_bounds();
    Constants::set_viewsize(1600, 900);
    dialog.update_screen(1600, 900);
    CHECK(dialog.get_bounds().getlt() == dragged.getlt());
    CHECK_FALSE(dialog.send_cursor(false, {0, 0}).handled);
    dialog.button_pressed(0);
    CHECK(submissions == 1);
    CHECK_FALSE(dialog.active_state());

    Constants::set_viewsize(800, 600);
}

TEST_CASE("Touch shop keeps the panel and separated modal controls inside the safe area")
{
    test_support::NxFile ui("UI.nx", nl::nx::ui);
    using namespace jrc;

    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(27, 0, 548, 320, true, false);
    Constants::fit_shop_ui(true);
    const auto panel = ShopLayout::panel_position(Constants::viewwidth(), Constants::viewheight());
    CHECK(Constants::usable_ui().contains(panel));
    CHECK(Constants::usable_ui().contains(panel + Point<int16_t>(ShopLayout::WIDTH, ShopLayout::HEIGHT)));

    int submissions = 0;
    DialogProbe dialog("Send a Gift", "Check the recipient before you submit.",
        {{"Character name", 13}, {"Message", 73}, {"Birthday", 8, Textfield::BrowserInput::Number}}, false,
        [&submissions](const std::vector<std::string>&, int32_t) { ++submissions; return false; });
    const auto confirm = dialog.touch_bounds(0);
    const auto cancel = dialog.touch_bounds(1);
    CHECK(confirm.width() > dialog.button_bounds(0).width());
    CHECK(confirm.height() > dialog.button_bounds(0).height());
    CHECK(confirm.r() < cancel.l());
    CHECK(Constants::usable_ui().contains(confirm.getrb()));

    Constants::set_usable_ui(27, 0, 548, 105, true, false, true);
    dialog.update_screen(Constants::viewwidth(), Constants::viewheight());
    dialog.update();
    CHECK(Constants::usable_ui().contains(dialog.touch_bounds(0).getrb()));
    CHECK(Constants::usable_ui().contains(dialog.touch_bounds(1).getrb()));
    dialog.button_pressed(1);
    CHECK_FALSE(dialog.active_state());
    CHECK(submissions == 0);

    Constants::fit_shop_ui(false);
    Constants::set_usable_ui(0, 0, 568, 320, false, false);
    Constants::set_viewsize(800, 600);
}
