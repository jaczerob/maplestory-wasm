#include <doctest/doctest.h>
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"

#include <vector>

using namespace jrc;

namespace
{
    using Rect = jrc::Rectangle<int16_t>;

    bool present(const Rect& rect) { return rect.width() > 0 && rect.height() > 0; }

    std::vector<Rect> interactive(const UnifiedHudLayout& layout)
    {
        std::vector<Rect> rects{layout.status, layout.buffs, layout.quest, layout.minimap, layout.chat, layout.exp};
        rects.insert(rects.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        if (layout.touch)
        {
            rects.insert(rects.end(), {layout.joystick, layout.attack, layout.jump, layout.pickup,
                layout.talk, layout.potion, layout.page});
            rects.insert(rects.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        }
        else
        {
            rects.insert(rects.end(), layout.action_cells.begin(), layout.action_cells.end());
            rects.insert(rects.end(), {layout.action_prev, layout.action_next});
        }
        return rects;
    }

    // Sets the viewport as the browser does and returns the resulting layout.
    UnifiedHudLayout surface(double width, double height, bool touch,
        double inset_left = 0, double inset_right = 0, double inset_top = 0, double inset_bottom = 0)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(inset_left, inset_top, width - inset_right, height - inset_bottom, touch, false);
        return UnifiedHudLayout::current();
    }

    void check_fits(const UnifiedHudLayout& layout)
    {
        const auto usable = Constants::usable_ui();
        const auto rects = interactive(layout);
        for (size_t i = 0; i < rects.size(); ++i)
        {
            CAPTURE(i);
            REQUIRE(present(rects[i]));
            CHECK(usable.contains(rects[i].getlt()));
            CHECK(usable.contains(rects[i].getrb()));
            for (size_t j = i + 1; j < rects.size(); ++j)
            {
                CAPTURE(j);
                CHECK_FALSE(rects[i].overlaps(rects[j]));
            }
        }
        for (const auto& area : {layout.chat_tray, layout.panel, layout.notifications})
        {
            REQUIRE(present(area));
            CHECK(usable.contains(area.getlt()));
            CHECK(usable.contains(area.getrb()));
        }
    }

    void check_touch_targets(const UnifiedHudLayout& layout)
    {
        const auto target = Constants::ui_pixels(44);
        std::vector<Rect> targets{layout.minimap, layout.chat, layout.potion, layout.page,
            layout.pickup, layout.talk, layout.jump, layout.attack};
        targets.insert(targets.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        targets.insert(targets.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        for (const auto& rect : targets)
        {
            CHECK(rect.width() >= target);
            CHECK(rect.height() >= target);
        }
        CHECK(layout.attack.width() >= Constants::ui_pixels(72));
        CHECK(layout.jump.width() >= Constants::ui_pixels(56));
        CHECK(layout.joystick.width() >= 3 * target);
    }
}

TEST_CASE("Touch layout fits a 568x320 landscape phone with asymmetric safe insets")
{
    const auto layout = surface(568, 320, true, 24, 12, 0, 0);
    CHECK(layout.touch);
    check_fits(layout);
    check_touch_targets(layout);
    CHECK(layout.skill_count >= 4);
    CHECK(layout.minimap_collapsed);
    CHECK(layout.quest_collapsed);
    CHECK(present(layout.minimap_panel));
    CHECK(present(layout.quest_panel));
    CHECK(layout.action_cells[0].width() == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Desktop layout at 568x320 keeps a twelve cell bar and every panel")
{
    const auto layout = surface(568, 320, false, 24, 12);
    CHECK_FALSE(layout.touch);
    check_fits(layout);
    CHECK(layout.joystick.width() == 0);
    CHECK(layout.skill_count == 0);
    for (const auto& cell : layout.action_cells) CHECK(cell.width() >= 32);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Desktop and touch layouts fit 1280x720 and 2560x1440 without collapsing")
{
    for (const auto size : {std::pair{1280.0, 720.0}, std::pair{2560.0, 1440.0}})
        for (const bool touch : {false, true})
        {
            CAPTURE(size.first);
            CAPTURE(touch);
            const auto layout = surface(size.first, size.second, touch);
            check_fits(layout);
            CHECK_FALSE(layout.minimap_collapsed);
            CHECK(layout.minimap_panel.width() == 0);
            if (touch)
            {
                check_touch_targets(layout);
                CHECK(layout.skill_count == UnifiedHudLayout::SKILL_CELLS);
            }
            else
            {
                CHECK_FALSE(layout.quest_collapsed);
                const auto center = (layout.action_cells.front().l() + layout.action_cells.back().r()) / 2;
                CHECK(std::abs(center - (Constants::usable_ui().l() + Constants::usable_ui().r()) / 2) <= 2);
            }
        }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Height pressure collapses the minimap and quest tracker before shrinking controls")
{
    const auto tall = surface(568, 420, true);
    const auto short_surface = surface(568, 320, true);
    CHECK(tall.attack.width() == short_surface.attack.width());
    CHECK(tall.joystick.width() == short_surface.joystick.width());
    CHECK_FALSE(tall.quest_collapsed);
    CHECK(short_surface.quest_collapsed);
    CHECK(short_surface.minimap_collapsed);
    CHECK(short_surface.minimap.height() == Constants::ui_pixels(44));
    CHECK(short_surface.quest.height() == Constants::ui_pixels(44));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A fractional scale keeps integer rects separated and touch targets at full size")
{
    const auto layout = surface(900, 500, true, 0, 0, 7, 3);
    CHECK(Constants::uiscale() != doctest::Approx(1.0));
    check_fits(layout);
    check_touch_targets(layout);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The pure overload matches current and rejects degenerate surfaces")
{
    const auto layout = surface(1280, 720, false);
    const auto pure = UnifiedHudLayout::compute(Constants::usable_ui(),
        Constants::viewwidth() / Constants::csswidth(), false);
    CHECK(pure.status.getlt() == layout.status.getlt());
    CHECK(pure.action_cells[11].getrb() == layout.action_cells[11].getrb());

    const auto tiny = UnifiedHudLayout::compute({0, 40, 0, 40}, 1.0, true);
    CHECK_FALSE(present(tiny.panel));
    CHECK_FALSE(present(tiny.attack));
    CHECK_FALSE(present(tiny.chat));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A software keyboard leaves only chat on short touch surfaces")
{
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    const auto editing = UnifiedHudLayout::current();
    CHECK_FALSE(present(editing.attack));
    CHECK_FALSE(present(editing.status));
    CHECK(editing.skill_count == 0);
    REQUIRE(present(editing.chat_tray));
    CHECK(Constants::usable_ui().contains(editing.chat_tray.getlt()));
    CHECK(Constants::usable_ui().contains(editing.chat_tray.getrb()));
    CHECK(present(editing.chat));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
