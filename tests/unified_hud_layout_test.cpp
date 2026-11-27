#include <doctest/doctest.h>
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace jrc;

namespace
{
    using Rect = jrc::Rectangle<int16_t>;

    bool present(const Rect& rect) { return rect.width() > 0 && rect.height() > 0; }

    int px(double css) { return Constants::ui_pixels(css); }

    // Every control that must stay visible, separate, and inside the usable rect.
    std::vector<Rect> controls(const UnifiedHudLayout& layout)
    {
        std::vector<Rect> rects{layout.badge, layout.name, layout.hp_bar, layout.buffs, layout.quest,
            layout.map_name, layout.minimap_button, layout.worldmap_button, layout.party_button, layout.autobattle,
            layout.chat};
        rects.insert(rects.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        if (layout.touch)
        {
            rects.insert(rects.end(), {layout.joystick, layout.attack, layout.jump, layout.talk, layout.page_button});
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

    // The in-game view: as surface, with the game zoom on (turn it off with Constants::zoom_game_ui(false)).
    UnifiedHudLayout live(double width, double height, double side_inset = 0, double bottom_inset = 0)
    {
        surface(width, height, true, side_inset, side_inset, 0, bottom_inset);
        REQUIRE(Constants::zoom_game_ui(true));
        return UnifiedHudLayout::current();
    }

    bool inside(const Rect& outer, const Rect& rect)
    {
        return present(rect) && outer.contains(rect.getlt()) && outer.contains(rect.getrb());
    }

    bool inside_usable(const Rect& rect)
    {
        return inside(Constants::usable_ui(), rect);
    }

    // The bottom of the controls: 4 above the EXP label, inside the usable rect's 2 px edge.
    int action_bottom(const UnifiedHudLayout& layout)
    {
        const int edge = layout.touch ? px(2) : Constants::hud_pixels(8);
        return std::min<int>(Constants::usable_ui().b() - edge, layout.exp_label.t() - Constants::hud_pixels(4));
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
             layout.chat_tray, layout.panel, layout.notifications})
            CHECK(inside_usable(area));
        // Every face lies inside its hit box.
        for (const auto& [face, hit] : {std::pair{layout.minimap_face, layout.minimap_button},
             std::pair{layout.worldmap_face, layout.worldmap_button}, std::pair{layout.party_face, layout.party_button},
             std::pair{layout.autobattle_face, layout.autobattle}, std::pair{layout.chat_face, layout.chat}})
            CHECK(inside(hit, face));
        for (size_t i = 0; i < layout.item_count; ++i) CHECK(inside(layout.items[i], layout.item_faces[i]));

        // The EXP line spans the screen's bottom edge through the safe insets; its label strip sits on it from the
        // left safe edge, and every control stays above the strip.
        const auto screen = Constants::screen_ui();
        CHECK(layout.exp == Rect(screen.l(), screen.r(),
            static_cast<int16_t>(screen.b() - Constants::hud_pixels(layout.touch ? 4 : 3)), screen.b()));
        CHECK(layout.exp_label.b() == layout.exp.t());
        CHECK(layout.exp_label.l() == Constants::usable_ui().l());
        CHECK(layout.exp_label.height() == px(16));
        for (const auto& rect : rects) CHECK(rect.b() < layout.exp_label.t());
        if (layout.touch)
        {
            CHECK(inside_usable(layout.page_dots));
            // The band runs from the icon row's left pad to the screen's top and right edges, behind the icons.
            CHECK(layout.band.t() == screen.t());
            CHECK(layout.band.r() == screen.r());
            CHECK(layout.band.l() == layout.icon_buttons[0].l() - Constants::hud_pixels(4));
            CHECK(layout.band.b() == layout.icon_buttons[0].b());
            for (const auto& icon : layout.icon_buttons) CHECK(inside(layout.band, icon));
        }
        else
            CHECK_FALSE(present(layout.band));
    }

    // Touch targets: Attack, Jump and the skill cells at least 44, item cells at least 40; smaller buttons grow
    // their hit boxes past their faces.
    void check_touch_targets(const UnifiedHudLayout& layout)
    {
        std::vector<Rect> large{layout.jump, layout.attack};
        large.insert(large.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        for (const auto& rect : large)
        {
            CHECK(rect.width() >= px(44));
            CHECK(rect.height() >= px(44));
        }
        for (size_t i = 0; i < layout.item_count; ++i)
        {
            CHECK(layout.items[i].width() >= px(40));
            CHECK(layout.items[i].height() >= px(40));
        }
        for (const auto& [face, hit] : {std::pair{layout.minimap_face, layout.minimap_button},
             std::pair{layout.worldmap_face, layout.worldmap_button}, std::pair{layout.party_face, layout.party_button},
             std::pair{layout.autobattle_face, layout.autobattle}})
        {
            CHECK(hit.width() > face.width());
            CHECK(hit.height() > face.height());
        }
        CHECK(layout.page_button.width() > layout.page_dots.width());
        CHECK(layout.chat.height() == px(32));
        CHECK(layout.chat.height() > layout.chat_face.height());
        CHECK(layout.joystick.width() >= 3 * px(44));
    }

    // The MSM touch cluster: Attack and Jump, the four-cell arc, the swap button, the item row and Talk, then the
    // joystick, Auto-Battle and chat on the bottom row.
    void check_cluster(const UnifiedHudLayout& layout)
    {
        const auto& usable = Constants::usable_ui();
        const int bottom = action_bottom(layout), inner = usable.r() - px(4);

        // Attack and Jump: equal 70 circles side by side, 4 apart, Jump 4 inside the right edge.
        for (const auto& circle : {layout.attack, layout.jump})
        {
            CHECK(circle.width() == px(70));
            CHECK(circle.height() == px(70));
        }
        CHECK(layout.attack.t() == layout.jump.t());
        CHECK(layout.jump.r() == inner);
        CHECK(layout.jump.l() - layout.attack.r() == px(4));
        CHECK(layout.attack.b() <= bottom);

        // Four 48 cells about 80 from Attack's centre at the measured angles; the lowest ends on the bottom.
        REQUIRE(layout.skill_count == 4);
        constexpr double ANGLES[] = {198, 152, 106, 62};
        const auto attack = std::pair{layout.attack.get_horizontal().center(), layout.attack.get_vertical().center()};
        int arc_top = bottom;
        for (size_t k = 0; k < layout.skill_count; ++k)
        {
            CAPTURE(k);
            const auto& cell = layout.skills[k];
            CHECK(cell.width() == px(48));
            CHECK(cell.height() == px(48));
            const double dx = cell.get_horizontal().center() - attack.first;
            const double dy = attack.second - cell.get_vertical().center();
            CHECK(std::hypot(dx, dy) >= px(80) - 2);
            CHECK(std::hypot(dx, dy) <= px(88) + 2);
            const double angle = std::fmod(std::atan2(dy, dx) * 180 / 3.14159265358979 + 360, 360);
            CHECK(std::abs(angle - ANGLES[k]) <= 2);
            CHECK(cell.b() <= bottom);
            arc_top = std::min<int>(arc_top, cell.t());
        }
        CHECK(layout.skills[0].b() == bottom);

        // The swap button: a 25 circle right-aligned with Jump just above it, its dots' strip above, and a hit box
        // reaching the usable edge, clear of the arc.
        const auto& page = layout.page_button;
        CHECK(layout.page_dots.width() == px(25));
        CHECK(layout.page_dots.r() == layout.jump.r());
        CHECK(layout.page_dots.b() == page.t());
        CHECK(page.r() == usable.r());
        CHECK(page.b() < layout.jump.t());
        CHECK(page.b() + px(8) >= layout.jump.t());
        for (size_t k = 0; k < layout.skill_count; ++k) CHECK(page.l() > layout.skills[k].r());

        // Item row: four 38 squares, 4 apart, 25 above the arc, right-aligned with Jump unless the party button
        // reaches the row, then on its left.
        REQUIRE(layout.item_count == UnifiedHudLayout::ITEM_CELLS);
        const auto& faces = layout.item_faces;
        for (size_t i = 0; i < layout.item_count; ++i)
        {
            CAPTURE(i);
            CHECK(faces[i].width() == px(38));
            CHECK(faces[i].height() == px(38));
            CHECK(faces[i].t() == faces[0].t());
            if (i > 0) CHECK(faces[i].l() - faces[i - 1].r() == px(4));
        }
        CHECK(arc_top - faces[0].b() == px(25));
        const auto& last = layout.items[layout.item_count - 1];
        if (layout.party_button.b() < layout.items[0].t()) CHECK(faces[layout.item_count - 1].r() == inner);
        else CHECK(last.r() < layout.party_button.l());

        // Talk: a 44 button left of the arc's second cell, centred on it.
        const auto& talk = layout.talk;
        CHECK(talk.width() == px(44));
        CHECK(talk.height() == px(44));
        CHECK(layout.skills[1].l() - talk.r() == px(4));
        CHECK(std::abs(talk.get_vertical().center() - layout.skills[1].get_vertical().center()) <= 1);

        // Bottom row: the joystick zone (ring 140, two thirds of it), then Auto-Battle (32) immediately left of the
        // chat bar (20 visible in a 32 hit box, up to 195 wide), both bottom-aligned with the lowest cell.
        CHECK(layout.joystick.width() <= 2 * px(105));
        CHECK(layout.joystick.b() <= bottom);
        CHECK(layout.joystick.height() >= 2 * (layout.joystick.width() / 3));
        CHECK(layout.joystick.l() >= usable.l() + px(2));
        CHECK(layout.autobattle_face.width() == px(32));
        CHECK(layout.autobattle_face.height() == px(32));
        CHECK(layout.autobattle_face.b() == bottom);
        CHECK(layout.chat_face.l() - layout.autobattle_face.r() == px(4));
        CHECK(layout.chat_face.height() == px(20));
        CHECK(layout.chat_face.b() == bottom);
        CHECK(layout.chat.b() == bottom);
        CHECK(layout.chat.width() <= px(195));
        CHECK(layout.chat.width() >= 2 * px(44));
        CHECK(layout.autobattle.l() > layout.joystick.r());
        CHECK(layout.chat.r() < layout.skills[0].l());
    }

    // The HUD pieces keep their spec sizes and places.
    void check_pieces(const UnifiedHudLayout& layout)
    {
        const auto hud = [](double css) { return Constants::hud_pixels(css); };
        const auto& usable = Constants::usable_ui();
        CHECK(layout.badge.width() == px(44));
        CHECK(layout.badge.height() == px(52));
        CHECK(layout.hp_bar.height() == hud(8));
        CHECK(layout.mp_bar.height() == hud(6));
        CHECK(layout.hp_bar.width() == layout.mp_bar.width());
        CHECK(layout.hp_bar.width() <= hud(180));
        CHECK(layout.name.b() <= layout.hp_bar.t());
        CHECK(layout.hp_bar.b() < layout.mp_bar.t());
        CHECK(layout.name.l() > layout.badge.r());
        CHECK(layout.buffs.t() > layout.badge.b());
        CHECK(layout.buffs.height() == hud(24));
        CHECK(layout.quest.width() <= hud(260));

        // Map row (name, minimap toggle, world map) under the icon row and right-aligned, then the party button.
        CHECK(layout.map_row.t() > layout.icon_buttons[0].b());
        CHECK(layout.worldmap_face.r() == layout.icon_buttons.back().r());
        CHECK(layout.minimap_button.r() < layout.worldmap_button.l());
        CHECK(layout.map_name.r() < layout.minimap_button.l());
        // Two 8 px gaps keep the bar values clear of the map name.
        CHECK(layout.map_name.l() >= layout.status.r() + 2 * hud(8));
        CHECK(layout.party_button.t() > layout.map_row.b());
        CHECK(layout.party_face.r() == layout.worldmap_face.r());
        CHECK(layout.party_menu.r() < layout.party_button.l());
        CHECK(layout.party_menu.t() == layout.party_button.t());
        CHECK(layout.party_menu.width() == hud(120));
        // Minimap card under them, right-aligned, at most 300 x 160.
        CHECK(layout.minimap_card.t() > layout.party_button.b());
        CHECK(layout.minimap_card.r() == layout.worldmap_face.r());
        CHECK(layout.minimap_card.width() <= hud(300));
        CHECK(layout.minimap_card.height() <= hud(160));
        CHECK(layout.chat_tray.b() == layout.chat.b());
        CHECK(layout.chat_tray.width() == std::min<int>(hud(360), layout.panel.width()));
        CHECK(layout.chat.width() <= hud(360));
        if (layout.touch)
        {
            // MSM hugs the safe area: a 2 px side edge, the badge on the top edge, and a smaller icon row and map
            // buttons (30 glyphs 32 apart on a 38 band, 21 map circles, a 25 party circle), each 4 below the last.
            CHECK(layout.badge.t() == usable.t());
            CHECK(layout.badge.l() == usable.l() + px(2));
            CHECK(layout.worldmap_face.r() == usable.r() - px(2));
            for (size_t i = 1; i < layout.icon_buttons.size(); ++i)
            {
                CHECK(layout.icon_buttons[i].l() - layout.icon_buttons[i - 1].l() == px(32));
                CHECK_FALSE(layout.icon_buttons[i].overlaps(layout.icon_buttons[i - 1]));
            }
            CHECK(layout.icon_buttons[0].height() == px(38));
            CHECK(layout.icon_glyph == px(30));
            for (const auto& face : {layout.minimap_face, layout.worldmap_face})
            {
                CHECK(face.width() == px(21));
                CHECK(face.height() == px(21));
                CHECK(face.t() - layout.band.b() == px(4));
            }
            CHECK(layout.party_face.width() == px(25));
            CHECK(layout.party_face.t() - layout.worldmap_face.b() == px(4));
            check_cluster(layout);
            // The open tray starts at the bar's left edge unless that would push it off the right side.
            CHECK(layout.chat_tray.l() <= layout.chat.l());
            CHECK(layout.chat_tray.r() <= usable.r() - px(2));
        }
        else
        {
            CHECK(layout.chat_tray.l() == usable.l() + hud(8));
            CHECK(layout.minimap_button.width() == hud(32));
            CHECK(layout.party_button.width() == hud(40));
            CHECK(layout.autobattle.width() == hud(44));
            CHECK(layout.chat.height() == hud(28));
            CHECK(layout.icon_glyph == 0);
            CHECK(layout.item_count == 0);
            // Desktop draws its hit boxes.
            CHECK(layout.minimap_face == layout.minimap_button);
            CHECK(layout.party_face == layout.party_button);
            CHECK(layout.autobattle_face == layout.autobattle);
            CHECK(layout.chat_face == layout.chat);
            // Room for the open glyph's square and a line of text.
            CHECK(layout.chat.width() >= 3 * layout.chat.height());
            CHECK(layout.autobattle.r() < layout.action_prev.l());
            CHECK(layout.action_cells.back().r() < layout.action_next.l());
        }
    }
}

TEST_CASE("The live 844x390 phone holds MSM's proportions inside its safe insets")
{
    // iPhone landscape: 47 CSS px side insets and a 21 px home-indicator inset.
    const auto layout = live(844, 390, 47, 21);
    const auto& usable = Constants::usable_ui();
    const auto screen = Constants::screen_ui();
    check_fits(layout);
    check_touch_targets(layout);
    check_pieces(layout);
    // The badge sits on the screen's top edge; the EXP bar lies under the home indicator at the screen's bottom.
    CHECK(usable.t() == screen.t());
    CHECK(layout.badge.t() == screen.t());
    CHECK(layout.exp.b() == screen.b());
    CHECK(layout.exp.b() > usable.b());
    CHECK(layout.exp.l() < usable.l());
    CHECK(layout.exp.r() > usable.r());
    // There is room for the whole chat bar (within rounding), the full 140 ring centred 125 from the left edge, and
    // four items beside Jump below the party button.
    CHECK(layout.chat.width() >= px(195) - 2);
    CHECK(layout.joystick.width() == 2 * px(105));
    CHECK(layout.joystick.get_horizontal().center() == usable.l() + px(125));
    CHECK(layout.item_count == UnifiedHudLayout::ITEM_CELLS);
    CHECK(layout.item_faces.back().r() == layout.jump.r());
    REQUIRE(Constants::zoom_game_ui(false));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Zoomed phone and tablet touch views hold the MSM cluster with four item cells")
{
    struct View { double width, height, side, bottom; };
    for (const View view : {View{568, 320, 0, 0}, View{844, 390, 47, 21}, View{932, 430, 59, 21},
             View{1280, 720, 0, 0}})
    {
        CAPTURE(view.width);
        const auto layout = live(view.width, view.height, view.side, view.bottom);
        check_fits(layout);
        check_touch_targets(layout);
        check_pieces(layout);
        CHECK(layout.skill_count == 4);
        CHECK(layout.item_count >= 3);
        CHECK(layout.badge.t() == Constants::screen_ui().t());
        CHECK(layout.exp.b() == Constants::screen_ui().b());
        REQUIRE(Constants::zoom_game_ui(false));
    }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A 568x320 phone with asymmetric insets moves the item row beside the party button and the joystick left")
{
    const auto layout = surface(568, 320, true, 24, 12, 0, 0);
    CHECK(layout.touch);
    check_fits(layout);
    check_touch_targets(layout);
    check_pieces(layout);
    // The party button reaches the row: its four cells sit on the button's left.
    CHECK(layout.party_button.b() >= layout.items[0].t());
    CHECK(layout.items[3].r() < layout.party_button.l());
    CHECK(layout.item_count == UnifiedHudLayout::ITEM_CELLS);
    // The chat keeps its minimum width; the joystick zone gives way, starting at the left edge.
    CHECK(layout.chat.width() == 2 * px(44));
    CHECK(layout.joystick.l() == Constants::usable_ui().l() + px(2));
    CHECK(layout.joystick.get_horizontal().center() < Constants::usable_ui().l() + px(125));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Touch keeps the canvas top as the usable top while desktop keeps its 0 origin")
{
    surface(844, 390, true);
    CHECK(Constants::usable_ui().t() == -Constants::VIEWYOFFSET);
    // A real top inset still counts.
    surface(844, 390, true, 0, 0, 20);
    CHECK(Constants::usable_ui().t() > -Constants::VIEWYOFFSET);
    CHECK(UnifiedHudLayout::current().badge.t() == Constants::usable_ui().t());
    surface(844, 390, false);
    CHECK(Constants::usable_ui().t() == 0);
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Touch controls stay whole down to the shortest surface that fits the item row, then keep chat only")
{
    bool whole = false, chat_only = false;
    for (double height = 280; height <= 330; ++height)
    {
        CAPTURE(height);
        const auto layout = surface(844, height, true);
        REQUIRE(present(layout.chat));
        CHECK(inside_usable(layout.chat));
        if (present(layout.attack))
        {
            whole = true;
            check_fits(layout);
            check_touch_targets(layout);
            check_pieces(layout);
            CHECK(layout.items[0].t() > layout.worldmap_button.b());
        }
        else
        {
            chat_only = true;
            CHECK_FALSE(present(layout.page_button));
            CHECK_FALSE(present(layout.talk));
            CHECK(layout.skill_count == 0);
            CHECK(layout.item_count == 0);
            CHECK_FALSE(present(layout.badge));
        }
    }
    CHECK(whole);
    CHECK(chat_only);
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
            }
            REQUIRE(Constants::zoom_game_ui(false));
        }
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("The 800x450 desktop HUD keeps its rects")
{
    Constants::set_viewport_metrics(1920, 1080, 1);
    Constants::set_usable_ui(0, 0, 1920, 1080, false, false);
    REQUIRE(Constants::zoom_game_ui(true));
    const auto layout = UnifiedHudLayout::current();
    CHECK(layout.badge == Rect(8, 63, 8, 73));
    CHECK(layout.hp_bar == Rect(71, 251, 34, 42));
    CHECK(layout.icon_buttons[0] == Rect(604, 648, 8, 52));
    CHECK(layout.icon_buttons[3] == Rect(748, 792, 8, 52));
    CHECK(layout.map_name == Rect(520, 720, 56, 88));
    CHECK(layout.minimap_button == Rect(724, 756, 56, 88));
    CHECK(layout.worldmap_button == Rect(760, 792, 56, 88));
    CHECK(layout.party_button == Rect(752, 792, 92, 132));
    CHECK(layout.party_menu == Rect(624, 744, 92, 196));
    CHECK(layout.minimap_card == Rect(492, 792, 136, 296));
    CHECK(layout.autobattle == Rect(432, 476, 368, 412));
    CHECK(layout.chat == Rect(8, 368, 383, 412));
    CHECK(layout.exp == Rect(0, 800, 436, 440));
    CHECK(layout.exp_label == Rect(0, 175, 416, 436));
    CHECK(layout.notifications == Rect(204, 596, 140, 240));
    REQUIRE(Constants::zoom_game_ui(false));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Height pressure collapses the quest tracker before shrinking controls")
{
    // 640 wide: the item row stays right of the quest column, so only the joystick's height limits it.
    const auto tall = surface(640, 420, true);
    const auto short_surface = surface(640, 320, true);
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
        Constants::hud_scale(), Constants::screen_ui());
    CHECK(pure.badge == layout.badge);
    CHECK(pure.minimap_card == layout.minimap_card);
    CHECK(pure.exp == layout.exp);
    CHECK(pure.action_cells[11].getrb() == layout.action_cells[11].getrb());

    const auto tiny = UnifiedHudLayout::compute({0, 40, 0, 40}, 1.0, true);
    CHECK_FALSE(present(tiny.panel));
    CHECK_FALSE(present(tiny.attack));
    CHECK_FALSE(present(tiny.chat));
    CHECK_FALSE(present(tiny.badge));
    CHECK_FALSE(present(tiny.autobattle));
    CHECK_FALSE(present(tiny.band));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("A software keyboard leaves only chat on short touch surfaces")
{
    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    const auto editing = UnifiedHudLayout::current();
    CHECK_FALSE(present(editing.attack));
    CHECK_FALSE(present(editing.page_button));
    CHECK_FALSE(present(editing.page_dots));
    CHECK_FALSE(present(editing.talk));
    CHECK(editing.item_count == 0);
    CHECK_FALSE(present(editing.badge));
    CHECK_FALSE(present(editing.band));
    CHECK_FALSE(present(editing.map_row));
    CHECK_FALSE(present(editing.party_button));
    CHECK_FALSE(present(editing.autobattle));
    CHECK_FALSE(present(editing.minimap_card));
    CHECK(editing.skill_count == 0);
    REQUIRE(present(editing.chat_tray));
    CHECK(inside_usable(editing.chat_tray));
    CHECK(inside_usable(editing.chat));
    CHECK(editing.chat.height() == px(32));
    CHECK(editing.chat_face.height() == px(20));
    CHECK(editing.chat_face.b() == editing.chat.b());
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
