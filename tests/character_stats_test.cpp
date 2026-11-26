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
        using UIStatsinfo::first_row;
        using UIStatsinfo::group;
        using UIStatsinfo::group_bounds;
        using UIStatsinfo::row_bounds;
        using UIStatsinfo::show_group;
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

    constexpr size_t BASE = 0, ATTACK = 1, DEFENSE = 2, OTHER = 3;

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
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


TEST_CASE("Character opens on the base stats and draws live stats, the AP chip, name, level, job and fame")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    CharStats stats(make_entry(0));
    stats.set_stat(Maplestat::FAME, static_cast<uint16_t>(-12));
    stats.set_total(Equipstat::STR, 60);
    stats.close_totalstats();
    Panel panel(stats);
    CHECK(panel.group() == BASE);
    CHECK(panel.is_active());

    panel.update_all_stats();
    panel.render();
    for (const char* text : {"Character", "AP 0", "Base", "Attack", "Defense", "Other", "berry", "Lv. 34", "Beginner",
             "Fame -12", "HP", "157 / 176", "105 / 105", "60 (53 + 7)"})
        CHECK_MESSAGE(drawn(text), text);
    // Rows of the other groups stay hidden.
    CHECK_FALSE(drawn("Crit rate"));
    CHECK_FALSE(drawn("Honor"));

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

    // Other groups have no AP buttons.
    panel.show_group(ATTACK);
    for (uint16_t id : ids)
        CHECK_FALSE(panel.button(id).is_active());
    panel.show_group(BASE);
    CHECK(panel.button(Panel::BT_STR).is_active());

    stats.set_stat(Maplestat::AP, 0);
    panel.update_all_stats();
    for (uint16_t id : ids)
        CHECK_FALSE(panel.button(id).is_active());
    packets.clear();
    panel.tap_button(Panel::BT_STR);
    CHECK(packets.empty());
    viewport(800, 600);
}

TEST_CASE("Tapping a group card shows its stat rows")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(1280, 720);
    const CharStats stats(make_entry(0));
    Panel panel(stats);

    struct Expected { size_t group; const char* shown; const char* hidden; };
    for (const auto& expected : {Expected{ATTACK, "Crit rate", "STR"}, Expected{DEFENSE, "W.DEF", "Crit rate"},
             Expected{OTHER, "Honor", "W.DEF"}, Expected{BASE, "STR", "Honor"}})
    {
        CAPTURE(expected.group);
        CHECK(panel.tap(panel.group_bounds(expected.group)));
        CHECK(panel.group() == expected.group);
        panel.render();
        CHECK(drawn(expected.shown));
        CHECK_FALSE(drawn(expected.hidden));
    }

    // Out-of-range groups and taps between cards change nothing.
    panel.show_group(4);
    CHECK(panel.group() == BASE);
    const auto first = panel.group_bounds(BASE);
    panel.tap(Point<int16_t>(first.get_horizontal().center(), static_cast<int16_t>(first.b() + 1)));
    CHECK(panel.group() == BASE);
    viewport(800, 600);
}

TEST_CASE("Stat rows scroll within bounds and AP buttons follow their rows")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    CharStats stats(make_entry(5));
    Panel panel(stats);
    const int16_t target = Constants::ui_pixels(44);

    // The compact panel shows only the first base rows: HP is in view, LUK is not.
    CHECK(panel.first_row() == 0);
    CHECK(panel.button(Panel::BT_HP).is_active());
    CHECK_FALSE(panel.button(Panel::BT_LUK).is_active());

    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 1);
    CHECK_FALSE(panel.button(Panel::BT_HP).is_active());
    panel.scroll_to_end();
    const size_t end = panel.first_row();
    CHECK(end >= 1);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == end);
    REQUIRE(panel.button(Panel::BT_LUK).is_active());
    panel.tap_button(Panel::BT_LUK);
    REQUIRE(packets.size() == 1);
    CHECK(spent_mask(packets[0]) == 0x200);
    for (uint16_t id : {Panel::BT_LUK, Panel::BT_INT})
    {
        CHECK(panel.area(id).height() >= target);
        CHECK(panel.area(id).width() >= target);
        CHECK(panel.stat_area().contains(panel.area(id).getlt()));
        CHECK(panel.stat_area().contains(panel.area(id).getrb()));
    }

    // A new group starts at its first row.
    panel.show_group(ATTACK);
    CHECK(panel.first_row() == 0);
    viewport(800, 600);
}

TEST_CASE("Dragging the scroll bar jumps to the matching row and a stray release ends the drag")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    const CharStats stats(make_entry(0));
    Panel panel(stats);
    panel.show_group(ATTACK);
    const auto list = panel.stat_area();
    const int16_t row = Constants::ui_pixels(44);
    // The bar sits a gap right of the rows and spans the rows in view.
    const auto x = static_cast<int16_t>(list.r() + Constants::ui_pixels(8) + Constants::ui_pixels(6));
    const Point<int16_t> bar_top(x, static_cast<int16_t>(list.t() + 1));
    const Point<int16_t> bar_bottom(x, static_cast<int16_t>(list.t() + list.height() / row * row - 1));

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

TEST_CASE("Groups, rows and AP buttons fit their columns at every size without layout warnings")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    const CharStats stats(make_entry(3));
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        const bool touch = size.x() == 568;
        viewport(size.x(), size.y(), touch);
        Panel panel(stats);
        LogCapture log;
        panel.render();
        CHECK_MESSAGE(log.str().empty(), log.str());

        const auto body = panel.body();
        const auto left_edge = static_cast<int16_t>(body.l() + body.width() * 20 / 100);
        const auto right_edge = static_cast<int16_t>(left_edge + body.width() * 42 / 100);
        for (size_t group = BASE; group <= OTHER; ++group)
        {
            const auto card = panel.group_bounds(group);
            CHECK(card.height() >= Constants::ui_pixels(44));
            CHECK(card.r() <= left_edge);
            CHECK(card.b() <= body.b());
        }
        CHECK(panel.stat_area().l() >= left_edge);
        CHECK(panel.stat_area().r() <= right_edge);
        for (uint16_t id : {Panel::BT_HP, Panel::BT_MP})
        {
            const auto box = panel.area(id);
            CHECK(panel.get_bounds().contains(box.getlt()));
            CHECK(panel.get_bounds().contains(box.getrb()));
            CHECK(box.height() >= Constants::ui_pixels(touch ? 44 : 36));
        }
        snapshot(artifact("stats-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
    }
    viewport(800, 600);
}
