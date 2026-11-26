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
        using UIStatsinfo::BT_DETAIL;
        using UIStatsinfo::BT_DEX;
        using UIStatsinfo::BT_HP;
        using UIStatsinfo::BT_INT;
        using UIStatsinfo::BT_LUK;
        using UIStatsinfo::BT_MP;
        using UIStatsinfo::BT_STR;
        using UIStatsinfo::content;
        using UIStatsinfo::detail_shown;
        using UIStatsinfo::first_row;
        using UIStatsinfo::selected_tab;

        explicit Panel(const CharStats& stats) : UIStatsinfo(stats)
        {
            update();
        }

        Button& button(uint16_t id) { return *buttons.at(id); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Rectangle<int16_t> tab_area(size_t tab) const { return chrome.at(tab + FIRST_TAB)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }

        bool tap(Point<int16_t> at)
        {
            ++press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        bool tap_button(uint16_t id)
        {
            const auto box = area(id);
            return tap({box.get_horizontal().center(), box.get_vertical().center()});
        }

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

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    StatsEntry make_entry(uint16_t ap)
    {
        StatsEntry entry{};
        entry.name = "berry";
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

TEST_CASE("Stats tab is selected by default and draws live character stats")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    CharStats stats(make_entry(0));
    stats.set_stat(Maplestat::FAME, static_cast<uint16_t>(-12));
    stats.set_total(Equipstat::STR, 60);
    stats.close_totalstats();
    Panel panel(stats);
    CHECK(panel.selected_tab() == 1);
    CHECK(panel.is_active());

    panel.update_all_stats();
    panel.render();
    for (const char* text : {"Character", "Equipment", "Stats", "berry", "Beginner", "157 / 176", "105 / 105",
             "60 (53 + 7)", "-12"})
        CHECK_MESSAGE(drawn(text), text);
    // Detail rows stay hidden until requested.
    CHECK_FALSE(drawn("Crit rate"));

    stats.set_stat(Maplestat::HP, 100);
    panel.update_all_stats();
    panel.render();
    CHECK(drawn("100 / 176"));
    CHECK_FALSE(drawn("157 / 176"));
    viewport(800, 600);
}

TEST_CASE("AP buttons are inert at zero AP and spend the right stat otherwise")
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
        CHECK(panel.button(id).is_visible());
        CHECK_FALSE(panel.button(id).is_active());
        panel.tap_button(id);
    }
    CHECK(packets.empty());
    CHECK(disables == 0);

    stats.set_stat(Maplestat::AP, 6);
    panel.update_all_stats();
    const uint32_t masks[] = {0x800, 0x2000, 0x40, 0x80, 0x100, 0x200};
    for (size_t i = 0; i < 6; ++i)
    {
        REQUIRE(panel.button(ids[i]).is_active());
        CHECK(panel.tap_button(ids[i]));
        REQUIRE(packets.size() == i + 1);
        CHECK(packets[i].size() == 10);
        CHECK(opcode(packets[i]) == 0x57);
        // HP and MP raise their maximum.
        CHECK(spent_mask(packets[i]) == masks[i]);
    }
    CHECK(disables == 6);

    stats.set_stat(Maplestat::AP, 0);
    panel.update_all_stats();
    for (uint16_t id : ids)
        CHECK_FALSE(panel.button(id).is_active());
    packets.clear();
    panel.tap_button(Panel::BT_STR);
    CHECK(packets.empty());
    viewport(800, 600);
}

TEST_CASE("Detail toggle adds the detailed stats and hides them again")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    const CharStats stats(make_entry(0));
    Panel panel(stats);
    CHECK_FALSE(panel.detail_shown());
    panel.render();
    CHECK_FALSE(drawn("Honor"));

    CHECK(panel.tap_button(Panel::BT_DETAIL));
    CHECK(panel.detail_shown());
    panel.scroll_to_end();
    panel.render();
    for (const char* text : {"Honor", "Jump", "Crit rate"})
        CHECK_MESSAGE(drawn(text), text);

    CHECK(panel.tap_button(Panel::BT_DETAIL));
    CHECK_FALSE(panel.detail_shown());
    panel.render();
    CHECK_FALSE(drawn("Honor"));
    viewport(800, 600);
}

TEST_CASE("Stat rows scroll within bounds and hide controls that scroll out")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    CharStats stats(make_entry(5));
    Panel panel(stats);
    const int16_t target = Constants::ui_pixels(44);

    // The compact panel shows only the first rows: HP is in view, LUK is not.
    CHECK(panel.first_row() == 0);
    CHECK(panel.button(Panel::BT_HP).is_visible());
    CHECK_FALSE(panel.button(Panel::BT_LUK).is_visible());
    CHECK_FALSE(panel.button(Panel::BT_LUK).is_active());
    packets.clear();

    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 1);
    panel.scroll_to_end();
    const size_t end = panel.first_row();
    CHECK(end > 1);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == end);
    CHECK(panel.button(Panel::BT_LUK).is_visible());
    CHECK_FALSE(panel.button(Panel::BT_HP).is_visible());
    panel.tap_button(Panel::BT_LUK);
    CHECK(packets.size() == 1);
    CHECK(spent_mask(packets[0]) == 0x200);
    for (uint16_t id : {Panel::BT_LUK, Panel::BT_INT})
    {
        CHECK(panel.area(id).height() >= target);
        CHECK(panel.area(id).width() >= target);
        CHECK(panel.content().contains(panel.area(id).getlt()));
        CHECK(panel.content().contains(panel.area(id).getrb()));
    }
    viewport(800, 600);
}

TEST_CASE("Dragging the scroll bar jumps to the matching row and a stray release ends the drag")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    const CharStats stats(make_entry(0));
    Panel panel(stats);
    const auto area = panel.content();
    const int16_t pitch = Constants::ui_pixels(44) + Constants::ui_pixels(4);
    const int16_t rows = (area.height() + Constants::ui_pixels(4)) / pitch;
    // The bar spans the visible rows at the right edge of the content.
    const Point<int16_t> bar_top(area.r() - 4, area.t() + 1);
    const Point<int16_t> bar_bottom(area.r() - 4, area.t() + rows * pitch - Constants::ui_pixels(4) - 1);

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

TEST_CASE("Equipment tab opens the equipment panel without leaving the stats tab selected")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    const CharStats stats(make_entry(0));
    Panel panel(stats);
    const int16_t target = Constants::ui_pixels(44);
    REQUIRE(menus.empty());

    // Tabs are full size touch targets below the title.
    for (size_t tab = 0; tab < 2; ++tab)
    {
        CHECK(panel.tab_area(tab).height() >= Constants::ui_pixels(Constants::touch_first() ? 44 : 40));
        CHECK(panel.tab_area(tab).width() >= target);
    }
    const auto equipment = panel.tab_area(0);
    CHECK(panel.tap({equipment.get_horizontal().center(), equipment.get_vertical().center()}));
    REQUIRE(menus.size() == 1);
    CHECK(menus[0] == KeyAction::EQUIPS);
    CHECK(panel.selected_tab() == 1);

    // Tapping the active tab changes nothing.
    const auto current = panel.tab_area(1);
    panel.tap({current.get_horizontal().center(), current.get_vertical().center()});
    CHECK(menus.size() == 1);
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
    CHECK(panel.tap({close.get_horizontal().center(), close.get_vertical().center()}));
    CHECK_FALSE(panel.is_active());
    viewport(800, 600);
}

TEST_CASE("Stats layout uses two columns on wide panels, one on narrow ones, without layout warnings")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    const CharStats stats(make_entry(3));
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(360, 640)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), size.x() != 1280);
        Panel panel(stats);
        LogCapture log;
        panel.render();
        CHECK(log.str().empty());
        const bool one_column = panel.content().width() < Constants::ui_pixels(420);
        CHECK((size.x() == 360) == one_column);
        // HP and MP share a row only in two columns.
        const auto hp = panel.area(Panel::BT_HP), mp = panel.area(Panel::BT_MP);
        CHECK((hp.t() == mp.t()) == !one_column);
        for (uint16_t id : {Panel::BT_HP, Panel::BT_MP})
        {
            const auto box = panel.area(id);
            CHECK(panel.get_bounds().contains(box.getlt()));
            CHECK(panel.get_bounds().contains(box.getrb()));
            CHECK(box.height() >= Constants::ui_pixels(44));
        }
        snapshot(artifact("stats-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
    }
    viewport(800, 600);
}
