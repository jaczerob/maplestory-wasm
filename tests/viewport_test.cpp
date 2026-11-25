#include <doctest/doctest.h>
#include "client/Constants.h"
#include "client/IO/Components/UIHudLayout.h"
#include <limits>

using namespace jrc;

TEST_CASE("Touch HUD targets fit safe landscape and retain primary controls on short surfaces")
{
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 311, true, false);
    const auto layout = TouchHudLayout::current();
    const auto usable = Constants::usable_ui();
    const std::array targets{layout.attack, layout.jump, layout.loot, layout.talk, layout.movement,
        layout.chat, layout.menu, layout.map, layout.quest, layout.potion, layout.page,
        layout.quickslots[0], layout.quickslots[1], layout.quickslots[2], layout.quickslots[3]};
    REQUIRE(layout.slot_count == 4);
    for (size_t i = 0; i < targets.size(); ++i)
    {
        CHECK(usable.contains(targets[i].getlt()));
        CHECK(usable.contains(targets[i].getrb()));
        CHECK(targets[i].width() >= Constants::ui_pixels(44));
        CHECK(targets[i].height() >= Constants::ui_pixels(44));
        for (size_t j = i + 1; j < targets.size(); ++j)
            CHECK_FALSE(targets[i].overlaps(targets[j]));
    }
    CHECK(layout.attack.width() >= Constants::ui_pixels(64));
    CHECK(layout.jump.width() >= Constants::ui_pixels(56));

    Constants::set_usable_ui(17, 5, 559, 250, true, false);
    const auto shorter = TouchHudLayout::current();
    CHECK(shorter.slot_count == 2);
    CHECK(shorter.quickslots[2].empty());
    CHECK(shorter.quickslots[3].empty());
    CHECK(shorter.attack.width() == layout.attack.width());
    CHECK(shorter.potion.l() == layout.potion.l());
    CHECK(shorter.quest.width() == Constants::ui_pixels(44));

    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    const auto editing = TouchHudLayout::current();
    CHECK(editing.attack.empty());
    CHECK(editing.slot_count == 0);
    CHECK(Constants::usable_ui().contains(editing.chat_tray.getlt()));
    CHECK(Constants::usable_ui().contains(editing.chat_tray.getrb()));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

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
    CHECK(Constants::hud_area().l() > Constants::usable_ui().l());
    CHECK(Constants::hud_area().r() < Constants::usable_ui().r());
    CHECK(!Constants::portrait_blocked());
    CHECK(Constants::worldwidth() == world_width);
    CHECK(Constants::worldheight() == world_height);

    Constants::set_usable_ui(24, 12, 546, 210, false, true);
    CHECK(Constants::hud_area().l() == Constants::usable_ui().l());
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
