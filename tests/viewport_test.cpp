#include <doctest/doctest.h>
#include "client/Constants.h"
#include <limits>

using namespace jrc;

TEST_CASE("Viewport metrics separate apparent size from framebuffer density")
{
    Constants::set_viewport_metrics(1920, 1080, 3);
    CHECK(Constants::viewwidth() == 1280);
    CHECK(Constants::viewheight() == 720);
    CHECK(Constants::worldwidth() == 1067);
    CHECK(Constants::worldheight() == 600);
    CHECK(Constants::uiscale() == doctest::Approx(1.5));
    CHECK(Constants::worldscale() == doctest::Approx(1.8));
    CHECK(Constants::density() == doctest::Approx(2.0));
    CHECK(Constants::framebufferwidth() == 3840);
    CHECK(Constants::framebufferheight() == 2160);

    Constants::set_viewport_metrics(1920, 1080, 1);
    CHECK(Constants::viewwidth() == 1280);
    CHECK(Constants::worldwidth() == 1067);
    CHECK(Constants::framebufferwidth() == 1920);

    Constants::set_viewport_metrics(1000, 750, 2);
    auto ui_point = Constants::ui_pointer(500, 375, false);
    auto backing_point = Constants::ui_pointer(Constants::framebufferwidth() / 2.0,
        Constants::framebufferheight() / 2.0, true);
    CHECK(ui_point.first == backing_point.first);
    CHECK(ui_point.second == backing_point.second);
    CHECK(ui_point.first == 400);
    CHECK(ui_point.second == 290);

    Constants::set_viewport_metrics(801, 601, 1.25);
    auto edge = Constants::ui_pointer(Constants::framebufferwidth(), Constants::framebufferheight(), true);
    CHECK(edge.first == Constants::viewwidth());
    CHECK(edge.second == Constants::viewheight() - Constants::VIEWYOFFSET);
    CHECK(Constants::csswidth() == 801);
    CHECK(Constants::cssheight() == 601);
    auto native_middle = Constants::ui_pointer(400.5, 300.5, false);
    auto wasm_middle = Constants::ui_pointer(Constants::framebufferwidth() / 2.0,
        Constants::framebufferheight() / 2.0, true);
    CHECK(native_middle.first == wasm_middle.first);
    CHECK(native_middle.second == wasm_middle.second);

    Constants::set_viewport_metrics(1920, 1080, 2);
    CHECK(Constants::framebufferwidth() == 3840);
    Constants::set_viewport_metrics(1920, 1080, 1);
    CHECK(Constants::framebufferwidth() == 1920);
    CHECK(Constants::viewwidth() == 1280);
    CHECK(Constants::viewheight() == 720);
}

TEST_CASE("Invalid viewport metrics leave the last usable viewport intact")
{
    Constants::set_viewport_metrics(800, 600, 1);
    Constants::set_viewport_metrics(0, 600, 1);
    Constants::set_viewport_metrics(-1, 600, 1);
    Constants::set_viewport_metrics(std::numeric_limits<double>::infinity(), 600, 1);
    Constants::set_viewport_metrics(800, 600, std::numeric_limits<double>::quiet_NaN());
    Constants::set_viewport_metrics(65535, 600, 1);
    Constants::set_viewport_metrics(800, 600, 0);
    CHECK(Constants::viewwidth() == 800);
    CHECK(Constants::viewheight() == 600);
    CHECK(Constants::framebufferwidth() == 800);
    CHECK(Constants::framebufferheight() == 600);

    auto bad_pointer = Constants::ui_pointer(std::numeric_limits<double>::quiet_NaN(), 0, false);
    CHECK(bad_pointer.first == 0);
    CHECK(bad_pointer.second == 0);
    auto huge_pointer = Constants::ui_pointer(std::numeric_limits<double>::max(), std::numeric_limits<double>::max(), false);
    CHECK(huge_pointer.first == 32767);
    CHECK(huge_pointer.second == 32767);
    auto huge_click = Constants::displayed_pointer(std::numeric_limits<double>::max(), std::numeric_limits<double>::max(), true);
    CHECK(huge_click.first == 2147483647);
    CHECK(huge_click.second == 2147483647);
    auto bad_click = Constants::displayed_pointer(std::numeric_limits<double>::infinity(), 0, false);
    CHECK(bad_click.first == 0);
    CHECK(bad_click.second == 0);
}

TEST_CASE("Framebuffer density respects the pixel budget")
{
    Constants::set_viewport_metrics(4000, 3000, 2);
    CHECK(Constants::density() < 0.832);
    CHECK(Constants::density() > 0.83);
    CHECK(static_cast<uint64_t>(Constants::framebufferwidth()) * Constants::framebufferheight() <= 8294400);
}

TEST_CASE("Pointer mapping uses current metrics after a resize without mouse movement")
{
    Constants::set_viewport_metrics(800, 600, 1);
    auto before_resize = Constants::ui_pointer(400, 300, false);
    Constants::set_viewport_metrics(1600, 900, 1);
    auto after_resize = Constants::ui_pointer(400, 300, false);
    CHECK(before_resize.first == 400);
    CHECK(before_resize.second == 290);
    CHECK(after_resize.first == 267);
    CHECK(after_resize.second == 190);
}

TEST_CASE("World pointer mapping inverts UI scale and preserves the legacy top offset")
{
    Constants::set_viewport_metrics(1920, 1080, 1);

    auto center = Constants::world_pointer(640, 350);
    CHECK(center.first == 534);
    CHECK(center.second == 290);

    auto negative = Constants::world_pointer(-120, -20);
    CHECK(negative.first == -100);
    CHECK(negative.second == -18);

    auto top = Constants::world_pointer(0, -Constants::VIEWYOFFSET);
    CHECK(top.second == -Constants::VIEWYOFFSET);
}

TEST_CASE("Legacy view size updates retain safe partial dimensions")
{
    Constants::set_viewsize(900, 700);
    Constants::set_viewsize(0, 500);
    Constants::set_viewsize(std::numeric_limits<int32_t>::max(), -1);
    CHECK(Constants::viewwidth() == 32767);
    CHECK(Constants::viewheight() == 500);
}

TEST_CASE("A compact surface separates usable insets and touch controls from world zoom")
{
    Constants::set_viewport_metrics(568, 320, 2);
    const auto world_width = Constants::worldwidth();
    const auto world_height = Constants::worldheight();
    Constants::set_usable_ui(24, 12, 546, 210, true, false);

    CHECK(Constants::usable_ui().l() == 30);
    CHECK(Constants::usable_ui().b() == 253);
    CHECK(!Constants::portrait_blocked());
    CHECK(Constants::worldwidth() == world_width);
    CHECK(Constants::worldheight() == world_height);

    Constants::set_usable_ui(24, 12, 546, 210, false, true);
    CHECK(!Constants::portrait_blocked());
    Constants::set_usable_ui(24, 12, 546, 210, true, true);
    CHECK(Constants::portrait_blocked());
}

TEST_CASE("Authored shop fits the safe area without shrinking again during editing")
{
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(22, 0, 546, 305, true, false);
    const auto world_width = Constants::worldwidth();
    REQUIRE(Constants::fit_shop_ui(true));
    const auto shop_scale = Constants::uiscale();
    CHECK(Constants::usable_ui().width() >= 800);
    CHECK(Constants::usable_ui().height() >= 600);

    Constants::set_usable_ui(22, 0, 546, 145, true, false, true);
    CHECK(Constants::uiscale() == shop_scale);
    CHECK(Constants::usable_ui().height() < 600);
    CHECK(Constants::worldwidth() == world_width);
    REQUIRE(Constants::fit_shop_ui(false));
    CHECK(Constants::uiscale() == 0.8);
}

TEST_CASE("The game UI zooms to a 640 x 360 CSS layout while the world and cursor keep their size")
{
    struct View { double css_width, css_height; int16_t width, height; double zoom; };
    for (const View view : {View{1920, 1080, 800, 450, 3}, View{1280, 800, 800, 500, 2},
             View{1024, 768, 800, 600, 1.6}, View{568, 320, 710, 400, 1}, View{2560, 720, 1600, 450, 2}})
    {
        CAPTURE(view.css_width);
        Constants::set_viewport_metrics(view.css_width, view.css_height, 1);
        Constants::set_usable_ui(0, 0, view.css_width, view.css_height, false, false);
        const Point<int16_t> world(Constants::worldwidth(), Constants::worldheight());
        const double plain_scale = Constants::uiscale();

        REQUIRE(Constants::zoom_game_ui(true));
        CHECK_FALSE(Constants::zoom_game_ui(true));
        CHECK(Constants::viewwidth() == view.width);
        CHECK(Constants::viewheight() == view.height);
        CHECK(Constants::ui_zoom() == doctest::Approx(view.zoom));
        // Every zoomed view matches the phone's proportions: 1.25 UI pixels per CSS pixel.
        CHECK(Constants::ui_per_css() == doctest::Approx(1.25));
        CHECK(Constants::ui_pixels(44) == 55);
        CHECK(Constants::worldwidth() == world.x());
        CHECK(Constants::worldheight() == world.y());
        CHECK(Constants::unzoomed_scale() * Constants::uiscale() == doctest::Approx(plain_scale));
        CHECK_FALSE(Constants::touch_first());
        const auto corner = Constants::ui_pointer(view.css_width, view.css_height, false);
        CHECK(corner.first == view.width);
        CHECK(corner.second == view.height - Constants::VIEWYOFFSET);

        REQUIRE(Constants::zoom_game_ui(false));
        CHECK(Constants::uiscale() == doctest::Approx(plain_scale));
        CHECK(Constants::ui_zoom() == 1.0);
        CHECK(Constants::unzoomed_scale() == 1.0);
    }
}

TEST_CASE("The zoom follows resizes and keeps insets, touch, and the shop fit")
{
    Constants::set_viewport_metrics(1920, 1080, 1);
    Constants::set_usable_ui(0, 0, 1920, 1080, false, false);
    REQUIRE(Constants::zoom_game_ui(true));

    // A resize applies the zoom before the browser reports new insets.
    Constants::set_viewport_metrics(1280, 800, 2);
    CHECK(Constants::viewwidth() == 800);
    CHECK(Constants::viewheight() == 500);
    CHECK(Constants::ui_per_css() == doctest::Approx(1.25));

    Constants::set_usable_ui(32, 20, 1248, 800, true, false);
    CHECK(Constants::touch_first());
    CHECK(Constants::usable_ui().l() == 20);
    CHECK(Constants::usable_ui().t() == 3);
    CHECK(Constants::usable_ui().r() == 780);
    CHECK(Constants::viewwidth() == 800);

    // Leaving the game for the Cash Shop drops the zoom and fits the shop as before.
    REQUIRE(Constants::zoom_game_ui(false));
    REQUIRE(Constants::fit_shop_ui(true));
    CHECK(Constants::ui_zoom() == 1.0);
    CHECK(Constants::ui_per_css() == doctest::Approx(Constants::viewwidth() / Constants::csswidth()));
    CHECK(Constants::uiscale() <= Constants::ui_scale_for(1280, 800));

    // A legacy fixed view never zooms.
    Constants::set_viewsize(800, 600);
    CHECK(Constants::ui_zoom() == 1.0);
    CHECK(Constants::ui_pixels(44) == 44);
}

TEST_CASE("The on-screen keyboard shortens usable_ui while layout_ui keeps the resting area")
{
    // 844 x 390 CSS px with 47 px side insets and a 21 px home indicator.
    Constants::set_viewport_metrics(844, 390, 3);
    Constants::set_usable_ui(47, 0, 797, 369, true, false);
    const auto resting = Constants::usable_ui();
    CHECK(Constants::layout_ui() == resting);
    CHECK_FALSE(Constants::keyboard_open());

    // An editor without a keyboard over the page, such as a hardware keyboard.
    Constants::set_usable_ui(47, 0, 797, 369, true, false, true);
    CHECK_FALSE(Constants::keyboard_open());

    // The keyboard covers 60 % of the height.
    Constants::set_usable_ui(47, 0, 797, 156, true, false, true);
    CHECK(Constants::keyboard_open());
    CHECK(Constants::layout_ui() == resting);
    CHECK(Constants::usable_ui().b() < resting.b());
    CHECK(Constants::usable_ui().l() == resting.l());

    // Closing it restores the resting area; a short area without an editor is no keyboard.
    Constants::set_usable_ui(47, 0, 797, 369, true, false);
    CHECK_FALSE(Constants::keyboard_open());
    CHECK(Constants::usable_ui() == resting);
    Constants::set_usable_ui(47, 0, 797, 156, true, false);
    CHECK_FALSE(Constants::keyboard_open());
    CHECK(Constants::layout_ui() == Constants::usable_ui());
}

TEST_CASE("A resize under an open keyboard resets layout_ui to the whole view")
{
    Constants::set_viewport_metrics(844, 390, 3);
    Constants::set_usable_ui(47, 0, 797, 369, true, false);
    Constants::set_viewport_metrics(932, 430, 3);
    Constants::set_usable_ui(47, 0, 885, 172, true, false, true);
    CHECK(Constants::layout_ui() == Constants::screen_ui());
    CHECK(Constants::keyboard_open());

    // Boundary: a usable bottom one UI pixel above layout_ui's counts; the same bottom does not.
    Constants::set_viewport_metrics(800, 600, 1);
    Constants::set_usable_ui(0, 0, 800, 600, true, false);
    Constants::set_usable_ui(0, 0, 800, 599, true, false, true);
    CHECK(Constants::keyboard_open());
    Constants::set_usable_ui(0, 0, 800, 600, true, false, true);
    CHECK_FALSE(Constants::keyboard_open());
}
