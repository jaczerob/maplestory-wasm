#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <list>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#define private public
#include "client/IO/Components/PanelShell.h"
#undef private

#include "support/assets.h"
#include "support/panel_doubles.h"
#include "support/render_capture.h"
#include <doctest/doctest.h>

#include "client/Character/CharStats.h"
#include "client/Constants.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIStatsInfo.h"
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;
    using namespace test_support;

    // The panel under test is production code; only its collaborators are doubles.
    class Panel : public UIStatsinfo
    {
    public:
        using UIStatsinfo::BT_DEX;
        using UIStatsinfo::BT_HP;
        using UIStatsinfo::BT_INT;
        using UIStatsinfo::BT_LUK;
        using UIStatsinfo::BT_MP;
        using UIStatsinfo::BT_STR;
        using UIStatsinfo::body;
        using UIStatsinfo::character_card;
        using UIStatsinfo::first_row;
        using UIStatsinfo::row_bounds;
        using UIStatsinfo::row_count;
        using UIStatsinfo::section_bounds;
        using UIStatsinfo::stat_area;

        explicit Panel(const CharStats& stats) : UIStatsinfo(stats)
        {
            update();
        }

        Button& button(uint16_t id) { return *buttons.at(id); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }

        bool tap(Point<int16_t> at)
        {
            ++press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        bool tap(const Rectangle<int16_t>& box) { return tap({box.get_horizontal().center(), box.get_vertical().center()}); }
        bool tap_button(uint16_t id) { return tap(area(id)); }

        void render()
        {
            draws.clear();
            rendered_text.clear();
            draw_checked(1.0f);
        }

        // Scrolls to the end of the list.
        void scroll_to_end()
        {
            for (int i = 0; i < 100; ++i)
                send_scroll(-1);
        }
    };

    constexpr size_t SECTIONS = 4;
    // Flat row indices: six Base rows (HP, MP, STR, DEX, INT, LUK), eight Attack, five Defense and three Other.
    constexpr size_t ROWS = 22, LUK_ROW = 5;

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    // CSS viewports giving the UI sizes every device gets: 800x450, 800x500, 800x600, and a 710x400 phone.
    struct View
    {
        double width, height;
        bool touch;
    };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 400, false}, {640, 480, false}, {568, 320, true}};

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& inner)
    {
        return inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() && inner.b() <= outer.b();
    }

    StatsEntry make_entry(uint16_t ap)
    {
        StatsEntry entry{};
        entry.name = "berry";
        entry.stats[Maplestat::LEVEL] = 34;
        entry.stats[Maplestat::HP] = 157;
        entry.stats[Maplestat::MAXHP] = 176;
        entry.stats[Maplestat::MP] = entry.stats[Maplestat::MAXMP] = 105;
        entry.stats[Maplestat::STR] = 53;
        entry.stats[Maplestat::DEX] = 9;
        entry.stats[Maplestat::INT] = entry.stats[Maplestat::LUK] = 4;
        entry.stats[Maplestat::AP] = ap;
        return entry;
    }

    class LogCapture
    {
    public:
        LogCapture() : previous(std::cerr.rdbuf(log.rdbuf())) {}
        ~LogCapture() { std::cerr.rdbuf(previous); }
        std::string str() const { return log.str(); }
    private:
        std::ostringstream log;
        std::streambuf* previous;
    };

    // Stat on the wire: opcode 0x57, then the stat mask at bytes 6-9.
    uint32_t spent_mask(const std::vector<int8_t>& packet)
    {
        uint32_t mask = 0;
        for (size_t byte = 0; byte < 4; ++byte)
            mask |= static_cast<uint32_t>(static_cast<uint8_t>(packet.at(6 + byte))) << (8 * byte);
        return mask;
    }
}

TEST_CASE("Monster contact deals damage with and without equipped defense")
{
    CharStats stats(StatsEntry{});

    CHECK(stats.calculate_damage(20) == 30);

    stats.set_total(Equipstat::WDEF, 4);
    CHECK(stats.calculate_damage(20) == 15);

    stats.set_reducedamage(0.2f);
    CHECK(stats.calculate_damage(20) == 12);
}


TEST_CASE("Character draws every section with live stats, the AP chip, name, level, job, damage and fame")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(640, 360);
    CharStats stats(make_entry(0));
    stats.set_stat(Maplestat::FAME, static_cast<uint16_t>(-12));
    stats.set_total(Equipstat::STR, 60);
    stats.close_totalstats();
    Panel panel(stats);
    CHECK(panel.is_active());

    panel.update_all_stats();
    panel.render();
    for (const char* text : {"Character", "AP 0", "Base", "Attack", "Defense", "Other", "berry", "Lv. 34", "Beginner",
             "Fame", "-12", "Damage", "HP", "157 / 176", "105 / 105", "60 (53 + 7)", "Crit rate", "W.DEF", "Honor"})
        CHECK_MESSAGE(drawn(text), text);
    // On a desktop the rows all fit without scrolling.
    CHECK(panel.row_count() == ROWS);
    for (size_t row = 0; row < ROWS; ++row)
        CHECK_FALSE(panel.row_bounds(row).empty());
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 0);

    stats.set_stat(Maplestat::HP, 100);
    panel.update_all_stats();
    panel.render();
    CHECK(drawn("100 / 176"));
    CHECK_FALSE(drawn("157 / 176"));
    viewport(800, 600);
}

TEST_CASE("AP buttons show on the base stats only while AP is available and spend the right stat")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    CharStats stats(make_entry(0));
    Panel panel(stats);
    const uint16_t ids[] = {Panel::BT_HP, Panel::BT_MP, Panel::BT_STR, Panel::BT_DEX, Panel::BT_INT, Panel::BT_LUK};
    for (uint16_t id : ids)
    {
        CAPTURE(id);
        CHECK_FALSE(panel.button(id).is_active());
        panel.tap_button(id);
    }
    CHECK(packets.empty());
    CHECK(disables == 0);

    stats.set_stat(Maplestat::AP, 6);
    panel.update_all_stats();
    panel.render();
    CHECK(drawn("AP 6"));
    const uint32_t masks[] = {0x800, 0x2000, 0x40, 0x80, 0x100, 0x200};
    for (size_t i = 0; i < 6; ++i)
    {
        REQUIRE(panel.button(ids[i]).is_active());
        // Each button sits at the right end of its stat row.
        const auto row = panel.row_bounds(i);
        CHECK(panel.area(ids[i]).r() == row.r());
        CHECK(panel.area(ids[i]).t() == row.t());
        CHECK(panel.tap_button(ids[i]));
        REQUIRE(packets.size() == i + 1);
        CHECK(packets[i].size() == 10);
        CHECK(opcode(packets[i]) == 0x57);
        // HP and MP raise their maximum.
        CHECK(spent_mask(packets[i]) == masks[i]);
    }
    CHECK(disables == 6);

    // Rows of the other sections have no AP button.
    for (size_t row = LUK_ROW + 1; row < ROWS; ++row)
        for (uint16_t id : ids)
            CHECK_FALSE(panel.area(id).overlaps(panel.row_bounds(row)));

    stats.set_stat(Maplestat::AP, 0);
    panel.update_all_stats();
    for (uint16_t id : ids)
        CHECK_FALSE(panel.button(id).is_active());
    packets.clear();
    panel.tap_button(Panel::BT_STR);
    CHECK(packets.empty());
    viewport(800, 600);
}

TEST_CASE("On a phone the sections scroll within bounds and AP buttons follow their rows with touch targets")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    CharStats stats(make_entry(5));
    Panel panel(stats);
    const int16_t target = Constants::ui_pixels(44);

    // The phone shows the first base rows: HP is in view, LUK is not.
    CHECK(panel.first_row() == 0);
    CHECK(panel.button(Panel::BT_HP).is_active());
    CHECK_FALSE(panel.button(Panel::BT_LUK).is_active());
    CHECK(panel.row_bounds(LUK_ROW).empty());

    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 1);
    panel.scroll_to_end();
    const size_t end = panel.first_row();
    CHECK(end > 1);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == end);
    // At the end the last rows of both columns are in view and HP has scrolled out.
    CHECK_FALSE(panel.row_bounds(ROWS - 1).empty());
    CHECK_FALSE(panel.row_bounds(ROWS - 4).empty());
    CHECK(panel.row_bounds(0).empty());
    CHECK_FALSE(panel.button(Panel::BT_HP).is_active());
    REQUIRE(panel.button(Panel::BT_LUK).is_active());
    panel.tap_button(Panel::BT_LUK);
    REQUIRE(packets.size() == 1);
    CHECK(spent_mask(packets[0]) == 0x200);
    for (uint16_t id : {Panel::BT_LUK, Panel::BT_INT})
    {
        CHECK(panel.area(id).height() >= target);
        CHECK(panel.area(id).width() >= target);
        CHECK(inside(panel.stat_area(), panel.area(id)));
    }
    // Partly scrolled-out cards are clipped to the stat area.
    for (size_t section = 0; section < SECTIONS; ++section)
        if (const auto card = panel.section_bounds(section); !card.empty())
            CHECK(inside(panel.stat_area(), card));
    CHECK(panel.section_bounds(SECTIONS).empty());
    CHECK(panel.row_bounds(ROWS).empty());
    viewport(800, 600);
}

TEST_CASE("Dragging the scroll bar jumps to the matching row and a stray release ends the drag")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    const CharStats stats(make_entry(0));
    Panel panel(stats);
    const auto list = panel.stat_area();
    // The bar sits in the padding right of the sections and spans the stat area.
    const auto x = static_cast<int16_t>(list.r() + Constants::ui_pixels(8) / 2);
    const Point<int16_t> bar_top(x, static_cast<int16_t>(list.t() + 1));
    const Point<int16_t> bar_bottom(x, static_cast<int16_t>(list.b() - 1));

    ++press_id;
    CHECK(panel.send_cursor(true, bar_bottom).handled);
    const size_t end = panel.first_row();
    CHECK(end > 0);
    // Moving the pressed pointer outside the panel keeps dragging; releasing there stops it.
    panel.remove_cursor(true, bar_top + Point<int16_t>(100, -50));
    CHECK(panel.first_row() == 0);
    panel.remove_cursor(false, bar_bottom);
    CHECK(panel.first_row() == 0);
    panel.send_cursor(false, bar_bottom);
    CHECK(panel.first_row() == 0);
    viewport(800, 600);
}

TEST_CASE("Close button and Escape close the panel, Escape release does not")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    const CharStats stats(make_entry(0));
    Panel panel(stats);

    panel.send_key(0, false, true);
    CHECK(panel.is_active());
    panel.send_key(0, true, false);
    CHECK(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());

    panel.toggle_active();
    REQUIRE(panel.is_active());
    const auto close = panel.close_area();
    CHECK(close.width() >= Constants::ui_pixels(44));
    CHECK(panel.tap(close));
    CHECK_FALSE(panel.is_active());
    viewport(800, 600);
}

TEST_CASE("The character card and two columns of section cards fill the body without overlaps at every view")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    const CharStats stats(make_entry(3));
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(Constants::viewheight());
        Panel panel(stats);
        LogCapture log;
        panel.render();
        CHECK_MESSAGE(log.str().empty(), log.str());

        // The character card on the left and the stat area beside it fill the body.
        const auto body = panel.body(), side = panel.character_card(), list = panel.stat_area();
        CHECK(inside(body, side));
        CHECK(inside(body, list));
        CHECK(side.r() < list.l());
        CHECK(side.height() * 10 >= body.height() * 9);
        CHECK((list.r() - side.l()) * 100 >= body.width() * 95);
        CHECK(side.width() * 4 >= body.width());

        // Cards in view stay in the stat area without overlapping; on a phone Defense starts below the view, under
        // the tall AP rows.
        std::array<Rectangle<int16_t>, SECTIONS> cards;
        for (size_t section = 0; section < SECTIONS; ++section)
        {
            cards[section] = panel.section_bounds(section);
            CHECK(cards[section].empty() == (view.touch && section == 2));
            if (cards[section].empty()) continue;
            CHECK(inside(list, cards[section]));
            for (size_t other = 0; other < section; ++other)
                CHECK_FALSE(cards[section].overlaps(cards[other]));
        }
        // Base and Defense stack on the left, Attack and Other on the right.
        CHECK(cards[0].r() < cards[1].l());
        CHECK(cards[0].t() == cards[1].t());
        if (!view.touch)
        {
            CHECK(cards[0].l() == cards[2].l());
            CHECK(cards[1].l() == cards[3].l());
            CHECK(cards[0].b() < cards[2].t());
            CHECK(cards[1].b() < cards[3].t());
        }

        // Rows sit inside their section's card without overlapping; on desktop every row fits and the cards
        // fill the stat area's height.
        const size_t first_rows[] = {0, 6, 14, 19, ROWS};
        int bottom = list.t();
        for (size_t section = 0; section < SECTIONS; ++section)
            for (size_t row = first_rows[section]; row < first_rows[section + 1]; ++row)
            {
                CAPTURE(row);
                const auto box = panel.row_bounds(row);
                if (!view.touch) CHECK_FALSE(box.empty());
                if (box.empty()) continue;
                CHECK(inside(cards[section], box));
                CHECK(box.height() >= Constants::ui_pixels(20));
                if (row + 1 < first_rows[section + 1] && !panel.row_bounds(row + 1).empty())
                    CHECK(box.b() <= panel.row_bounds(row + 1).t());
                bottom = std::max<int>(bottom, cards[section].b());
            }
        if (!view.touch)
            CHECK((bottom - list.t()) * 100 >= list.height() * 85);

        // AP buttons sit on their rows with touch targets on a phone.
        for (uint16_t id : {Panel::BT_HP, Panel::BT_MP})
        {
            const auto box = panel.area(id);
            REQUIRE(panel.button(id).is_active());
            CHECK(inside(list, box));
            CHECK(box.height() >= Constants::ui_pixels(view.touch ? 44 : 20));
        }
        snapshot(artifact("stats-" + std::to_string(Constants::viewwidth()) + "x" +
            std::to_string(Constants::viewheight()) + ".ppm"), Constants::viewwidth(), Constants::viewheight());
    }
    viewport(800, 600);
}
