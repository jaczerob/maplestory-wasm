#include <doctest/doctest.h>

#include "support/hud_doubles.h"

#include "client/Character/ExpTable.h"
#include "client/Constants.h"
#include "client/IO/Components/UnifiedHudLayout.h"
#include "client/IO/UITypes/UIPlayerStatus.h"

#include <algorithm>

using namespace jrc;

namespace
{
    CharStats make_stats(const std::string& name)
    {
        StatsEntry entry{};
        entry.name = name;
        entry.stats[Maplestat::LEVEL] = 10;
        entry.stats[Maplestat::MAXHP] = 100;
        entry.stats[Maplestat::MAXMP] = 100;
        entry.stats[Maplestat::HP] = 100;
        entry.stats[Maplestat::MP] = 100;
        return CharStats(entry);
    }

    bool drawn(const std::string& text)
    {
        return std::find(test_support::drawn_text.begin(), test_support::drawn_text.end(), text) !=
            test_support::drawn_text.end();
    }
}

TEST_CASE("Player status fills the layout status and EXP rects with readable values")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    CharStats stats = make_stats("Status");
    UIPlayerStatus status(stats);
    const auto layout = UnifiedHudLayout::current();
    CHECK(status.panel_bounds() == layout.status);
    CHECK(status.is_in_range({layout.status.get_horizontal().center(), layout.status.get_vertical().center()}));
    CHECK_FALSE(status.is_in_range({layout.exp.l(), layout.exp.t()}));

    status.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "[100/100]") == 2);
    CHECK(drawn("Lv. 10"));
    CHECK(drawn("Status"));
    CHECK(drawn("0[0.00%]"));

    stats.set_stat(Maplestat::HP, 0);
    stats.set_stat(Maplestat::MP, 0);
    stats.set_total(Equipstat::HP, 0);
    stats.set_total(Equipstat::MP, 0);
    stats.set_stat(Maplestat::LEVEL, ExpTable::LEVELCAP);
    status.update();
    test_support::drawn_text.clear();
    status.draw(1.0f);
    CHECK(std::count(test_support::drawn_text.begin(), test_support::drawn_text.end(), "[0/0]") == 2);
    CHECK(drawn("Lv. " + std::to_string(ExpTable::LEVELCAP)));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}

TEST_CASE("Long names are shortened to the status rect and the panel follows resizes")
{
    test_support::HudFixture hud;
    Constants::set_viewport_metrics(568, 320, 1);
    Constants::set_usable_ui(24, 0, 556, 320, true, false);
    const std::string name(60, 'N');
    CharStats stats = make_stats(name);
    UIPlayerStatus status(stats);
    status.draw(1.0f);
    CHECK_FALSE(drawn(name));
    const auto shortened = std::find_if(test_support::drawn_text.begin(), test_support::drawn_text.end(),
        [](const std::string& text) { return text.size() > 3 && text.compare(text.size() - 3, 3, "...") == 0; });
    REQUIRE(shortened != test_support::drawn_text.end());
    CHECK(static_cast<int>(shortened->size()) * 6 <= UnifiedHudLayout::current().status.width());

    Constants::set_viewport_metrics(1280, 720, 1);
    Constants::set_usable_ui(0, 0, 1280, 720, false, false);
    status.update_screen(Constants::viewwidth(), Constants::viewheight());
    CHECK(status.panel_bounds() == UnifiedHudLayout::current().status);

    Constants::set_viewport_metrics(568, 320, 2);
    Constants::set_usable_ui(17, 5, 559, 134, true, false, true);
    status.update();
    CHECK(status.panel_bounds().width() == 0);
    test_support::drawn_text.clear();
    status.draw(1.0f);
    CHECK_FALSE(drawn("Lv. 10"));
    Constants::set_viewsize(Constants::VIEWWIDTH, Constants::VIEWHEIGHT);
}
