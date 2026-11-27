#include <doctest/doctest.h>
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"

#include <cmath>
#include <vector>

using namespace jrc;

namespace
{
    using Rect = jrc::Rectangle<int16_t>;

    bool present(const Rect& rect) { return rect.width() > 0 && rect.height() > 0; }

    // Every control that must stay visible, separate, and inside the usable rect.
    std::vector<Rect> controls(const UnifiedHudLayout& layout)
    {
        std::vector<Rect> rects{layout.badge, layout.name, layout.hp_bar, layout.mp_bar, layout.buffs, layout.quest,
            layout.map_name, layout.minimap_button, layout.worldmap_button, layout.party_button, layout.autobattle,
            layout.chat, layout.exp};
        rects.insert(rects.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        if (layout.touch)
        {
            rects.insert(rects.end(), {layout.joystick, layout.attack, layout.jump, layout.pickup,
                layout.talk, layout.page_dots});
            rects.insert(rects.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
            rects.insert(rects.end(), layout.items.begin(), layout.items.begin() + layout.item_count);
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

    bool inside_usable(const Rect& rect)
    {
        const auto& usable = Constants::usable_ui();
        return present(rect) && usable.contains(rect.getlt()) && usable.contains(rect.getrb());
    }

    void check_fits(const UnifiedHudLayout& layout)
    {
        const auto rects = controls(layout);
        for (size_t i = 0; i < rects.size(); ++i)
        {
            CAPTURE(i);
            CHECK(inside_usable(rects[i]));
            for (size_t j = i + 1; j < rects.size(); ++j)
            {
                CAPTURE(j);
                CHECK_FALSE(rects[i].overlaps(rects[j]));
            }
        }
        // Popovers and decorations may cover the playfield but stay on screen.
        for (const auto& area : {layout.status, layout.map_row, layout.minimap_card, layout.party_menu,
             layout.chat_tray, layout.exp_label, layout.panel, layout.notifications})
            CHECK(inside_usable(area));
        // The label strip sits directly on the EXP line, which spans the usable width at its bottom edge.
        CHECK(layout.exp_label.b() == layout.exp.t());
        CHECK(layout.exp.l() == Constants::usable_ui().l());
        CHECK(layout.exp.r() == Constants::usable_ui().r());
        CHECK(layout.exp.b() == Constants::usable_ui().b());
        CHECK(layout.exp.height() == Constants::hud_pixels(3));
        CHECK(layout.exp_label.height() == Constants::ui_pixels(16));
    }

    void check_touch_targets(const UnifiedHudLayout& layout)
    {
        const auto target = Constants::ui_pixels(44);
        std::vector<Rect> targets{layout.minimap_button, layout.worldmap_button, layout.party_button, layout.autobattle,
            layout.page_dots, layout.pickup, layout.talk, layout.jump, layout.attack};
        targets.insert(targets.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        targets.insert(targets.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        targets.insert(targets.end(), layout.items.begin(), layout.items.begin() + layout.item_count);
        for (const auto& rect : targets)
        {
            CHECK(rect.width() >= target);
            CHECK(rect.height() >= target);
        }
        CHECK(layout.chat.height() >= target);
        CHECK(layout.attack.width() >= Constants::ui_pixels(72));
        CHECK(layout.jump.width() >= Constants::ui_pixels(56));
        CHECK(layout.joystick.width() >= 3 * target);
    }

    // Revision 3 touch bottom: chat centred between the joystick and auto-battle, and the item row with page dots
    // above the arc's lowest cell.
    void check_touch_bottom(const UnifiedHudLayout& layout)
    {
        const auto px = [](double css) { return Constants::ui_pixels(css); };
        // The chat hit box is a 44 px row at the bottom, at most 360 wide, never under the joystick or the arc.
        CHECK(layout.chat.height() == px(44));
        CHECK(layout.chat.b() == layout.joystick.b());
        CHECK(layout.chat.l() >= layout.joystick.r() + px(8));
        CHECK(layout.chat.r() + px(8) <= layout.autobattle.l());
        CHECK(layout.chat.width() >= 2 * px(44));
        CHECK(std::abs((layout.chat.l() - layout.joystick.r()) - (layout.autobattle.l() - layout.chat.r())) <= 1);
        for (size_t k = 0; k < layout.skill_count; ++k) CHECK(layout.chat.r() < layout.skills[k].l());
        CHECK(layout.joystick.height() >= 2 * (layout.joystick.width() / 3));
        // Auto-battle shares the bottom row, just left of the arc's lowest cell.
        CHECK(layout.autobattle.b() == layout.chat.b());
        if (layout.skill_count > 0) CHECK(layout.skills[0].l() - layout.autobattle.r() <= px(8) + 1);

        // One to four equal square cells in a row with the page dots' target under it, on the bottom row.
        REQUIRE(layout.item_count >= 1);
        CHECK(layout.item_count <= UnifiedHudLayout::ITEM_CELLS);
        const auto& first = layout.items[0];
        const auto& last = layout.items[layout.item_count - 1];
        for (size_t i = 0; i < layout.item_count; ++i)
        {
            CAPTURE(i);
            CHECK(layout.items[i].width() == px(44));
            CHECK(layout.items[i].height() == px(44));
            CHECK(layout.items[i].t() == first.t());
            if (i > 0) CHECK(layout.items[i - 1].r() < layout.items[i].l());
        }
        CHECK(layout.page_dots.t() > first.b());
        CHECK(layout.page_dots.t() - first.b() <= px(4));
        CHECK(layout.page_dots.l() == first.l());
        CHECK(layout.page_dots.r() <= last.r());
        CHECK(layout.page_dots.b() < layout.chat.t());
        CHECK(layout.page_dots.b() + px(4) >= layout.chat.t());
        // The row is above the arc's lowest cell; row and dots stay clear of the arc, party button, and joystick.
        CHECK(first.b() < layout.skills[0].t());
        CHECK(first.l() >= layout.joystick.r() + px(8));
        for (const auto& rect : {first, last, layout.page_dots})
        {
            CHECK_FALSE(rect.overlaps(layout.party_button));
            CHECK_FALSE(rect.overlaps(layout.quest));
            for (size_t k = 0; k < layout.skill_count; ++k) CHECK_FALSE(rect.overlaps(layout.skills[k]));
        }
    }

    // The new HUD pieces keep their spec sizes and places.
    void check_pieces(const UnifiedHudLayout& layout)
    {
        const auto px = [](double css) { return Constants::hud_pixels(css); };
        CHECK(layout.badge.width() == Constants::ui_pixels(44));
        CHECK(layout.badge.height() == Constants::ui_pixels(52));
        CHECK(layout.hp_bar.height() == px(8));
        CHECK(layout.mp_bar.height() == px(6));
        CHECK(layout.hp_bar.width() == layout.mp_bar.width());
        CHECK(layout.hp_bar.width() <= px(180));
        CHECK(layout.name.b() <= layout.hp_bar.t());
        CHECK(layout.hp_bar.b() < layout.mp_bar.t());
        CHECK(layout.name.l() > layout.badge.r());
        CHECK(layout.buffs.t() > layout.badge.b());
        CHECK(layout.buffs.height() == px(24));
        CHECK(layout.quest.width() <= px(260));

        // Map row (name, minimap toggle, world map) under the icon row and right-aligned, or, compact,
        // on the icon row's left.
        if (layout.map_row.t() == layout.icon_buttons[0].t())
            CHECK(layout.worldmap_button.r() < layout.icon_buttons[0].l());
        else
        {
            CHECK(layout.map_row.t() > layout.icon_buttons[0].b());
            CHECK(layout.worldmap_button.r() == layout.icon_buttons.back().r());
        }
        CHECK(layout.minimap_button.r() < layout.worldmap_button.l());
        CHECK(layout.map_name.r() < layout.minimap_button.l());
        // Two 8 px gaps keep the bar values clear of the map name.
        CHECK(layout.map_name.l() >= layout.status.r() + 2 * px(8));
        // Party button under the map row, its menu column to its left.
        CHECK(layout.party_button.t() > layout.map_row.b());
        CHECK(layout.party_button.r() == layout.worldmap_button.r());
        CHECK(layout.party_menu.r() < layout.party_button.l());
        CHECK(layout.party_menu.t() == layout.party_button.t());
        CHECK(layout.party_menu.width() == px(120));
        // Minimap card under them, right-aligned, at most 300 x 160.
        CHECK(layout.minimap_card.t() > layout.party_button.b());
        CHECK(layout.minimap_card.r() == layout.worldmap_button.r());
        CHECK(layout.minimap_card.width() <= px(300));
        CHECK(layout.minimap_card.height() <= px(160));
        // Auto-battle: a 44 circle beside the bottom-right controls.
        CHECK(layout.autobattle.width() == px(44));
        CHECK(layout.autobattle.height() == px(44));
        CHECK(layout.chat_tray.b() == layout.chat.b());
        CHECK(layout.chat_tray.width() == std::min<int>(px(360), Constants::usable_ui().width() - 2 * px(8)));
        CHECK(layout.chat.width() <= px(360));
        if (layout.touch)
        {
            check_touch_bottom(layout);
            // The open tray starts at the bar's left edge unless that would push it off the right side.
            CHECK(layout.chat_tray.l() <= layout.chat.l());
            CHECK(layout.chat_tray.r() <= Constants::usable_ui().r() - px(8));
        }
        else
        {
            CHECK(layout.chat_tray.l() == Constants::usable_ui().l() + px(8));
            CHECK(layout.minimap_button.width() == px(32));
            CHECK(layout.party_button.width() == px(40));
            CHECK(layout.chat.height() == px(28));
            // Room for the open glyph's square and a line of text.
            CHECK(layout.chat.width() >= 3 * layout.chat.height());
            CHECK(layout.autobattle.r() < layout.action_prev.l());
            CHECK(layout.action_cells.back().r() < layout.action_next.l());
        }
    }
}

TEST_CASE("Touch layout fits a 568x320 landscape phone with asymmetric safe insets")
{
    const auto layout = surface(568, 320, true, 24, 12, 0, 0);
    CHECK(layout.touch);
    check_fits(layout);
    check_touch_targets(layout);
    check_pieces(layout);
    // The compact column keeps the skill arc: the map buttons share the icon row.
    CHECK(layout.skill_count >= 4);
    CHECK(layout.map_row.t() == layout.icon_buttons[0].t());
    CHECK(layout.action_cells[0].width() == 0);
    // The insets leave room for fewer than four item cells.
    CHECK(layout.item_count < UnifiedHudLayout::ITEM_CELLS);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Zoomed 568x320, 844x390, and 1280x720 touch views hold four item cells, the page dots, and the chat bar")
{
    for (const auto size : {std::pair{568.0, 320.0}, std::pair{844.0, 390.0}, std::pair{1280.0, 720.0}})
    {
        CAPTURE(size.first);
        Constants::set_viewport_metrics(size.first, size.second, 1);
        Constants::set_usable_ui(0, 0, size.first, size.second, true, false);
        REQUIRE(Constants::zoom_game_ui(true));
        const auto layout = UnifiedHudLayout::current();
        check_fits(layout);
        check_touch_targets(layout);
        check_pieces(layout);
        CHECK(layout.item_count == UnifiedHudLayout::ITEM_CELLS);
        CHECK(layout.skill_count >= 4);
        CHECK(layout.chat.width() >= Constants::ui_pixels(120));
        // No round chat button remains at the left edge.
        CHECK(layout.chat.l() > layout.joystick.r());
        REQUIRE(Constants::zoom_game_ui(false));
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Desktop layout at 568x320 keeps a twelve cell bar, auto-battle, and chat")
{
    const auto layout = surface(568, 320, false, 24, 12);
    CHECK_FALSE(layout.touch);
    check_fits(layout);
    check_pieces(layout);
    CHECK(layout.joystick.width() == 0);
    CHECK(layout.skill_count == 0);
    for (const auto& cell : layout.action_cells) CHECK(cell.width() >= 32);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Desktop and touch layouts fit 1280x720, 1920x1080, and 2560x1440 at full size")
{
    for (const auto size : {std::pair{1280.0, 720.0}, std::pair{1920.0, 1080.0}, std::pair{2560.0, 1440.0}})
        for (const bool touch : {false, true})
        {
            CAPTURE(size.first);
            CAPTURE(touch);
            const auto layout = surface(size.first, size.second, touch);
            check_fits(layout);
            check_pieces(layout);
            CHECK(layout.hp_bar.width() == Constants::hud_pixels(180));
            CHECK(layout.minimap_card.width() == Constants::hud_pixels(300));
            CHECK(layout.minimap_card.height() == Constants::hud_pixels(160));
            CHECK_FALSE(layout.quest_collapsed);
            CHECK(layout.map_row.t() > layout.icon_buttons[0].b());
            if (touch)
            {
                check_touch_targets(layout);
                CHECK(layout.skill_count == UnifiedHudLayout::SKILL_CELLS);
            }
            else
            {
                // The bar sits at the right; chat takes its full width on the left.
                CHECK(layout.action_next.r() == Constants::usable_ui().r() - Constants::hud_pixels(8));
                CHECK(layout.chat.width() == Constants::hud_pixels(360));
                CHECK(layout.chat.b() == layout.action_cells.back().b());
            }
        }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The zoomed game views 800x450, 800x500, 800x600, and 710x400 fit the whole HUD")
{
    struct View { double css_width, css_height; int16_t width, height; };
    for (const View view : {View{1920, 1080, 800, 450}, View{1280, 800, 800, 500}, View{1024, 768, 800, 600},
             View{568, 320, 710, 400}})
        for (const bool touch : {false, true})
        {
            CAPTURE(view.css_width);
            CAPTURE(touch);
            Constants::set_viewport_metrics(view.css_width, view.css_height, 1);
            Constants::set_usable_ui(0, 0, view.css_width, view.css_height, touch, false);
            REQUIRE(Constants::zoom_game_ui(true));
            REQUIRE(Constants::viewwidth() == view.width);
            REQUIRE(Constants::viewheight() == view.height);
            const auto layout = UnifiedHudLayout::current();
            check_fits(layout);
            check_pieces(layout);
            if (touch)
            {
                check_touch_targets(layout);
                CHECK(layout.skill_count >= 4);
            }
            else
            {
                for (const auto& cell : layout.action_cells) CHECK(cell.width() >= 34);
                CHECK(layout.action_cells.back().r() <= Constants::usable_ui().r());
                MESSAGE(view.width << "x" << view.height << ": cell " << layout.action_cells[0].width()
                    << ", bar " << layout.action_prev.l() << ".." << layout.action_next.r() << ", chat "
                    << layout.chat.l() << "," << layout.chat.t() << ".." << layout.chat.r() << "," << layout.chat.b());
            }
            REQUIRE(Constants::zoom_game_ui(false));
        }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Height pressure collapses the quest tracker before shrinking controls")
{
    const auto tall = surface(568, 420, true);
    const auto short_surface = surface(568, 320, true);
    CHECK(tall.attack.width() == short_surface.attack.width());
    CHECK(tall.joystick.width() == short_surface.joystick.width());
    CHECK(tall.autobattle.width() == short_surface.autobattle.width());
    CHECK_FALSE(tall.quest_collapsed);
    CHECK(short_surface.quest_collapsed);
    CHECK(short_surface.quest.height() == Constants::ui_pixels(44));
    CHECK(present(short_surface.quest_panel));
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
    const auto pure = UnifiedHudLayout::compute(Constants::usable_ui(), Constants::ui_per_css(), false,
        Constants::hud_scale());
    CHECK(pure.badge == layout.badge);
    CHECK(pure.minimap_card == layout.minimap_card);
    CHECK(pure.action_cells[11].getrb() == layout.action_cells[11].getrb());

    const auto tiny = UnifiedHudLayout::compute({0, 40, 0, 40}, 1.0, true);
    CHECK_FALSE(present(tiny.panel));
    CHECK_FALSE(present(tiny.attack));
    CHECK_FALSE(present(tiny.chat));
    CHECK_FALSE(present(tiny.badge));
    CHECK_FALSE(present(tiny.autobattle));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A software keyboard leaves only chat on short touch surfaces")
{
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    const auto editing = UnifiedHudLayout::current();
    CHECK_FALSE(present(editing.attack));
    CHECK_FALSE(present(editing.page_dots));
    CHECK(editing.item_count == 0);
    CHECK_FALSE(present(editing.badge));
    CHECK_FALSE(present(editing.map_row));
    CHECK_FALSE(present(editing.party_button));
    CHECK_FALSE(present(editing.autobattle));
    CHECK_FALSE(present(editing.minimap_card));
    CHECK(editing.skill_count == 0);
    REQUIRE(present(editing.chat_tray));
    CHECK(inside_usable(editing.chat_tray));
    CHECK(inside_usable(editing.chat));
    CHECK(editing.chat.height() == Constants::ui_pixels(44));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Desktop draws the HUD at DESKTOP_HUD_SCALE while touch and text boxes keep full size")
{
    const auto desktop = surface(1280, 720, false);
    CHECK(Constants::hud_scale() == doctest::Approx(Constants::DESKTOP_HUD_SCALE));
    CHECK(Constants::hud_pixels(40) < Constants::ui_pixels(40));
    const auto full = UnifiedHudLayout::compute(Constants::usable_ui(), Constants::ui_per_css(), false);
    CHECK(desktop.icon_buttons[0].width() < full.icon_buttons[0].width());
    CHECK(desktop.autobattle.width() < full.autobattle.width());
    CHECK(desktop.hp_bar.height() < full.hp_bar.height());
    // Text boxes keep their size so the level and the EXP label still fit.
    CHECK(desktop.badge.width() == full.badge.width());
    CHECK(desktop.badge.height() == full.badge.height());
    CHECK(desktop.exp_label.width() == full.exp_label.width());
    check_fits(desktop);

    const auto touch = surface(1280, 720, true);
    CHECK(Constants::hud_scale() == 1.0);
    CHECK(Constants::hud_pixels(40) == Constants::ui_pixels(40));
    const auto touch_full = UnifiedHudLayout::compute(Constants::usable_ui(), Constants::ui_per_css(), true);
    CHECK(touch.icon_buttons[0] == touch_full.icon_buttons[0]);
    CHECK(touch.attack == touch_full.attack);
    check_touch_targets(touch);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The desktop action bar is two rows of six between page arrows that span both rows")
{
    for (const auto size : {std::pair{1280.0, 720.0}, std::pair{1920.0, 1080.0}, std::pair{568.0, 320.0}})
    {
        CAPTURE(size.first);
        const auto layout = surface(size.first, size.second, false);
        const auto& cells = layout.action_cells;
        for (size_t i = 0; i < 6; ++i)
        {
            CAPTURE(i);
            const auto& top = cells[i];
            const auto& below = cells[i + 6];
            CHECK(top.l() == below.l());
            CHECK(top.width() == below.width());
            CHECK(top.b() < below.t());
            CHECK(top.t() == cells[0].t());
            CHECK(below.b() == cells[6].b());
            if (i > 0) CHECK(cells[i - 1].r() < top.l());
        }
        CHECK(layout.action_prev.t() == cells[0].t());
        CHECK(layout.action_prev.b() == cells[11].b());
        CHECK(layout.action_next.t() == cells[0].t());
        CHECK(layout.action_next.b() == cells[11].b());
        CHECK(layout.action_prev.r() < cells[0].l());
        CHECK(cells[5].r() < layout.action_next.l());
        check_fits(layout);
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
