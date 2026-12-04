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
#include "client/Net/TypedField.h"
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;
    using namespace test_support;

    // The panel under test is production code; only its collaborators are doubles.
    class Panel : public UIStatsinfo
    {
    public:
        using UIStatsinfo::BT_AUTO;
        using UIStatsinfo::BT_CATEGORY;
        using UIStatsinfo::BT_INFO;
        using UIStatsinfo::BT_REDEEM;
        using UIStatsinfo::BT_DEX;
        using UIStatsinfo::BT_HP;
        using UIStatsinfo::BT_MP;
        using UIStatsinfo::BT_INT;
        using UIStatsinfo::BT_LUK;
        using UIStatsinfo::BT_STR;
        using UIStatsinfo::ap_chip;
        using UIStatsinfo::body;
        using UIStatsinfo::header_actions;
        using UIStatsinfo::category;
        using UIStatsinfo::category_column;
        using UIStatsinfo::character_card;
        using UIStatsinfo::row_bounds;
        using UIStatsinfo::row_count;
        using UIStatsinfo::stat_area;

        explicit Panel(const CharStats& stats) : UIStatsinfo(stats)
        {
            update();
        }

        Button& button(uint16_t id) { return *buttons.at(id); }
        bool selected(size_t category) const
        {
            return static_cast<const PanelButton&>(*buttons.at(static_cast<uint16_t>(BT_CATEGORY + category)))
                .is_selected();
        }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        Rectangle<int16_t> category_area(size_t category) const
        {
            return area(static_cast<uint16_t>(BT_CATEGORY + category));
        }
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
        bool pick(size_t category) { return tap(category_area(category)); }

        void render()
        {
            draws.clear();
            rendered_text.clear();
            draw_checked(1.0f);
        }
    };

    constexpr size_t CATEGORIES = 4, ABILITIES = 0, ATTACK = 1;
    // Rows of each category; every Abilities row (HP, MP, STR, DEX, INT, LUK) has a + button.
    const std::vector<std::vector<std::string>> ROW_LABELS{
        {"HP", "MP", "STR", "DEX", "INT", "LUK"},
        {"Damage", "Attack", "Accuracy", "Crit rate", "Min crit", "Max crit", "Boss dmg", "Ignore DEF"},
        {"W.DEF", "M.DEF", "Avoid", "Resist", "Stance"},
        {"Speed", "Jump", "Honor"}};
    const uint16_t PLUS_IDS[] = {Panel::BT_HP, Panel::BT_MP, Panel::BT_STR, Panel::BT_DEX, Panel::BT_INT,
        Panel::BT_LUK};
    constexpr size_t PLUS = 6;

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
        return !inner.empty() && inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() &&
            inner.b() <= outer.b();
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
}

void jrc::game::TypedField::spend_ap(Maplestat::Id stat) { test_support::commands.push_back(test_support::call("spend_ap", stat)); }

TEST_CASE("Monster contact deals damage with and without equipped defense")
{
    CharStats stats(StatsEntry{});

    CHECK(stats.calculate_damage(20) == 30);

    stats.set_total(Equipstat::WDEF, 4);
    CHECK(stats.calculate_damage(20) == 15);

    stats.set_reducedamage(0.2f);
    CHECK(stats.calculate_damage(20) == 12);
}

TEST_CASE("Each category button shows only its rows beside the AP chip and the character card")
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
    CHECK(panel.category() == ABILITIES);

    panel.update_all_stats();
    for (size_t category = CATEGORIES; category-- > 0;)
    {
        CAPTURE(category);
        CHECK(panel.pick(category));
        CHECK(panel.category() == category);
        for (size_t other = 0; other < CATEGORIES; ++other)
            CHECK(panel.selected(other) == (other == category));
        CHECK(panel.row_count() == ROW_LABELS[category].size());
        CHECK(panel.row_bounds(panel.row_count()).empty());
        panel.render();
        for (const char* text : {"Character Stats", "Abilities", "Attack", "Defense", "Other", "AP 0", "berry",
                 "Lv. 34", "Beginner", "Fame", "-12", "Damage"})
            CHECK_MESSAGE(drawn(text), text);
        for (size_t other = 0; other < CATEGORIES; ++other)
            for (const auto& label : ROW_LABELS[other])
                // Attack and Damage also label a category button and a card tile.
                if (label != "Attack" && label != "Damage")
                    CHECK_MESSAGE(drawn(label) == (other == category), label);
    }
    CHECK(panel.category() == ABILITIES);
    CHECK(drawn("157 / 176"));
    CHECK(drawn("105 / 105"));
    CHECK(drawn("60 (53 + 7)"));

    // Picking the selected category again keeps it; live stats redraw.
    CHECK(panel.pick(ABILITIES));
    CHECK(panel.category() == ABILITIES);
    stats.set_stat(Maplestat::HP, 100);
    panel.update_all_stats();
    panel.render();
    CHECK(drawn("100 / 176"));
    CHECK_FALSE(drawn("157 / 176"));

    // A press on the backdrop changes nothing.
    CHECK(panel.tap(Point<int16_t>(1, 1)));
    CHECK(panel.is_active());
    CHECK(panel.category() == ABILITIES);
    viewport(800, 600);
}

TEST_CASE("+ buttons show on every Abilities row only while AP is available and each press spends once")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(640, 360);
    CharStats stats(make_entry(0));
    Panel panel(stats);
    for (uint16_t id : PLUS_IDS)
    {
        CAPTURE(id);
        CHECK_FALSE(panel.button(id).is_active());
        panel.tap_button(id);
    }
    CHECK(commands.empty());
    CHECK(disables == 0);

    stats.set_stat(Maplestat::AP, 6);
    panel.update_all_stats();
    panel.render();
    CHECK(drawn("AP 6"));
    // HP and MP raise their maximum.
    const Maplestat::Id raised[] = {Maplestat::MAXHP, Maplestat::MAXMP, Maplestat::STR, Maplestat::DEX, Maplestat::INT,
        Maplestat::LUK};
    for (size_t i = 0; i < PLUS; ++i)
    {
        CAPTURE(i);
        REQUIRE(panel.button(PLUS_IDS[i]).is_active());
        // Each button is a square at the right end of its row.
        const auto row = panel.row_bounds(i), box = panel.area(PLUS_IDS[i]);
        CHECK(box.r() == row.r());
        CHECK(box.t() == row.t());
        CHECK(box.b() == row.b());
        CHECK(box.width() == box.height());
        // A repeated down event of the same press does not send again.
        const Point<int16_t> at(box.get_horizontal().center(), box.get_vertical().center());
        ++press_id;
        CHECK(panel.send_cursor(true, at).handled);
        panel.send_cursor(true, at);
        panel.send_cursor(false, at);
        REQUIRE(commands.size() == i + 1);
        CHECK(commands[i] == call("spend_ap", raised[i]));
    }
    CHECK(disables == 6);

    // Other categories hide the buttons; their old places send nothing.
    commands.clear();
    std::vector<Rectangle<int16_t>> places;
    for (uint16_t id : PLUS_IDS)
        places.push_back(panel.area(id));
    CHECK(panel.pick(ATTACK));
    for (size_t i = 0; i < PLUS; ++i)
    {
        CHECK_FALSE(panel.button(PLUS_IDS[i]).is_active());
        panel.tap(places[i]);
    }
    CHECK(commands.empty());
    CHECK(panel.pick(ABILITIES));
    for (uint16_t id : PLUS_IDS)
        CHECK(panel.button(id).is_active());

    stats.set_stat(Maplestat::AP, 0);
    panel.update_all_stats();
    for (uint16_t id : PLUS_IDS)
        CHECK_FALSE(panel.button(id).is_active());
    for (uint16_t id : PLUS_IDS)
        panel.tap_button(id);
    CHECK(commands.empty());
    viewport(800, 600);
}

TEST_CASE("Auto sends the remaining AP to the job's primary stat only for jobs with one")
{
    NxFile ui("UI.nx", nl::nx::ui);
    for (const auto& view : VIEWS)
    {
        CAPTURE(view.width);
        reset_doubles();
        viewport(view.width, view.height, view.touch);
        auto entry = make_entry(0);
        entry.stats[Maplestat::JOB] = 110;
        CharStats stats(entry);
        Panel panel(stats);
        CHECK_FALSE(panel.button(Panel::BT_AUTO).is_active());
        panel.tap_button(Panel::BT_AUTO);
        CHECK(commands.empty());

        stats.set_stat(Maplestat::AP, 7);
        panel.update_all_stats();
        REQUIRE(panel.button(Panel::BT_AUTO).is_active());
        // Auto sits in the header beside Info and Redeem EXP without covering them or the AP chip.
        const auto box = panel.area(Panel::BT_AUTO);
        CHECK(inside(panel.header_actions(), box));
        for (const auto& other : {panel.area(Panel::BT_INFO), panel.area(Panel::BT_REDEEM), panel.ap_chip()})
            CHECK_FALSE(box.overlaps(other));
        CHECK(panel.tap_button(Panel::BT_AUTO));
        // A level 34 warrior with 9 DEX is below its DEX target (68), so all 7 AP raise DEX.
        CHECK(commands == std::vector<std::string>{call("auto_assign_ap", Maplestat::DEX, 7)});
        CHECK(disables == 1);

        // A beginner has no primary stat.
        commands.clear();
        stats.set_stat(Maplestat::JOB, 0);
        panel.update_all_stats();
        CHECK_FALSE(panel.button(Panel::BT_AUTO).is_active());
        panel.tap(box);
        CHECK(commands.empty());
    }
    viewport(800, 600);
}

TEST_CASE("On a phone category buttons keep touch targets and the + rows grow as far as the table allows")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    viewport(568, 320, true);
    CharStats stats(make_entry(5));
    Panel panel(stats);
    const int16_t target = Constants::ui_pixels(44);
    for (size_t category = 0; category < CATEGORIES; ++category)
        CHECK(panel.category_area(category).height() >= target);
    // Touch has no category heading: the six + rows share the whole table height equally, up to a touch target.
    const auto list = panel.stat_area();
    const int16_t height = panel.row_bounds(0).height();
    CHECK(panel.row_bounds(0).t() == list.t());
    CHECK(height <= target);
    CHECK(height > panel.body().height() * 7 / 100);
    CHECK(panel.row_bounds(PLUS - 1).b() <= list.b());
    CHECK(panel.row_bounds(PLUS - 1).b() + static_cast<int>(PLUS) > list.b());
    for (size_t i = 0; i < PLUS; ++i)
    {
        CAPTURE(i);
        const auto box = panel.area(PLUS_IDS[i]);
        REQUIRE(panel.button(PLUS_IDS[i]).is_active());
        CHECK(box.height() == height);
        CHECK(box.width() == height);
        CHECK(inside(panel.row_bounds(i), box));
    }
    CHECK(panel.tap_button(Panel::BT_MP));
    CHECK(panel.tap_button(Panel::BT_LUK));
    CHECK(commands == std::vector<std::string>{call("spend_ap", Maplestat::MAXMP), call("spend_ap", Maplestat::LUK)});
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

TEST_CASE("Categories, the striped table and the character card fill the body without overlaps at every view")
{
    NxFile ui("UI.nx", nl::nx::ui);
    reset_doubles();
    const CharStats stats(make_entry(3));
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(Constants::viewheight());
        Panel panel(stats);

        // Three columns side by side: categories, the table (42%) and the character card (35%).
        const auto body = panel.body(), nav = panel.category_column(), list = panel.stat_area();
        const auto side = panel.character_card();
        for (const auto& column : {nav, list, side})
        {
            CHECK(inside(body, column));
            CHECK(column.height() * 10 >= body.height() * 9);
        }
        CHECK(nav.r() < list.l());
        CHECK(list.r() < side.l());
        CHECK(list.width() * 100 >= body.width() * 41);
        CHECK(list.width() * 100 <= body.width() * 43);
        CHECK(side.width() * 100 >= body.width() * 34);
        CHECK(side.width() * 100 <= body.width() * 36);
        CHECK(nav.width() * 100 >= body.width() * 15);

        // The AP chip sits at the right of the header actions, before Close; the table starts under a category
        // heading on desktop and at the top of its column on touch.
        const auto chip = panel.ap_chip(), actions = panel.header_actions();
        CHECK(inside(actions, chip));
        CHECK(chip.r() == actions.r());
        CHECK(chip.r() <= panel.close_area().l());
        CHECK((panel.row_bounds(0).t() == list.t()) == view.touch);

        // Category buttons stack inside their column without overlapping.
        const int16_t target = Constants::ui_pixels(view.touch ? 44 : 34);
        for (size_t category = 0; category < CATEGORIES; ++category)
        {
            const auto box = panel.category_area(category);
            CHECK(inside(nav, box));
            CHECK(box.width() == nav.width());
            CHECK(box.height() >= target);
            if (category > 0) CHECK(panel.category_area(category - 1).b() < box.t());
        }

        // Every category's rows run down the table's width, 7% of the body tall, without gaps or overlaps;
        // on touch the + rows grow toward a touch target within the table.
        const int row = body.height() * 7 / 100, target_row = Constants::ui_pixels(44);
        for (size_t category = CATEGORIES; category-- > 0;)
        {
            CAPTURE(category);
            REQUIRE(panel.pick(category));
            LogCapture log;
            panel.render();
            CHECK_MESSAGE(log.str().empty(), log.str());
            for (size_t i = 0; i < panel.row_count(); ++i)
            {
                CAPTURE(i);
                const auto box = panel.row_bounds(i);
                const bool plus = category == ABILITIES;
                CHECK(inside(list, box));
                CHECK(box.l() == list.l());
                CHECK(box.r() == list.r());
                if (plus && view.touch)
                {
                    CHECK(box.height() == panel.row_bounds(0).height());
                    CHECK(box.height() >= row);
                    CHECK(box.height() <= target_row);
                }
                else
                    CHECK(box.height() == row);
                if (i > 0) CHECK(panel.row_bounds(i - 1).b() == box.t());
                if (plus) CHECK(inside(box, panel.area(PLUS_IDS[i])));
            }
        }
        snapshot(artifact("stats-" + std::to_string(Constants::viewwidth()) + "x" +
            std::to_string(Constants::viewheight()) + ".ppm"), Constants::viewwidth(), Constants::viewheight());
    }
    viewport(800, 600);
}
