#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <list>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <memory>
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
#include "client/Data/ItemData.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIItemInventory.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/Net/InventoryCommands.h"
#include "client/Net/MiniGame.h"
#include "client/Net/Pets.h"
#include "client/IO/UITypes/UIPetIgnore.h"
#include "client/Net/PlayerShop.h"
#include "client/Net/Seating.h"
#include "client/Net/SpecialItems.h"
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;
    using namespace test_support;

    constexpr size_t EQUIP_TAB = 0, USE_TAB = 1, SETUP_TAB = 2, ETC_TAB = 3, CASH_TAB = 4;
    constexpr int32_t RED_POTION = 2000000, SINGLE_POTION = 2000001, SCROLL = 2040000, ETC_ITEM = 4000019,
        SETUP_ITEM = 3010000, TOP = 1040002, WEAPON = 1312004, CASH_CAP = 1002969, WORN_TOP = 1040003;
    constexpr int16_t STACK = 50, ETC_STACK = 10, CELL = 40, GAP = 4;

    struct Assets
    {
        NxFile ui{"UI.nx", nl::nx::ui};
        NxFile character{"Character.nx", nl::nx::character};
        NxFile strings{"String.nx", nl::nx::string};
        NxFile item{"Item.nx", nl::nx::item};
    };

    void viewport(double width, double height, bool touch = false)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
    }

    // One item in each tab: a stack of potions, a lone potion, a scroll, and so on.
    void stock(Inventory& inventory, uint8_t slots = 24)
    {
        for (auto type : {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP, InventoryType::ETC,
                 InventoryType::CASH})
            inventory.set_slotmax(type, slots);
        inventory.add_item(InventoryType::EQUIP, 1, TOP, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::EQUIP, 2, WEAPON, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::USE, 1, RED_POTION, false, -1, STACK, "", 0);
        inventory.add_item(InventoryType::USE, 2, SINGLE_POTION, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::USE, 3, SCROLL, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::SETUP, 1, SETUP_ITEM, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::ETC, 1, ETC_ITEM, false, -1, ETC_STACK, "", 0);
        inventory.set_meso(1234567);
    }

    // Worn: a top and a cash cap.
    void dress(Inventory& inventory)
    {
        inventory.add_item(InventoryType::EQUIPPED, Equipslot::TOP, WORN_TOP, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::EQUIPPED, 100 + Equipslot::CAP, CASH_CAP, true, -1, 1, "", 0);
    }

    class Panel : public UIItemInventory
    {
    public:
        using UIItemInventory::BT_ACTION;
        using UIItemInventory::BT_PET_IGNORE;
        using UIItemInventory::BT_PET_NEXT;
        using UIItemInventory::shown_pet;
        using UIItemInventory::BT_CLOSE_ITEM;
        using UIItemInventory::BT_DROP;
        using UIItemInventory::BT_GATHER;
        using UIItemInventory::BT_SORT;
        using UIItemInventory::BT_TAB;
        using UIItemInventory::body;
        using UIItemInventory::columns;
        using UIItemInventory::compare_card;
        using UIItemInventory::comparing;
        using UIItemInventory::current_tab;
        using UIItemInventory::figure_area;
        using UIItemInventory::first_row;
        using UIItemInventory::footer_area;
        using UIItemInventory::item_card;
        using UIItemInventory::layer_bounds;
        using UIItemInventory::left_pane;
        using UIItemInventory::right_pane;
        using UIItemInventory::popup_open;
        using UIItemInventory::scroll_area;
        using UIItemInventory::selection;
        using UIItemInventory::show_tab;
        using UIItemInventory::slot_at;
        using UIItemInventory::slot_bounds;
        using UIItemInventory::tab_glyph;
        using UIItemInventory::tab_index;
        using UIItemInventory::visible_rows;

        explicit Panel(const Inventory& inventory, const CharStats* stats = nullptr)
            : UIItemInventory(inventory, nullptr, stats)
        {
            update();
        }

        Point<int16_t> center(int16_t slot) const { return middle(slot_bounds(slot)); }

        Rectangle<int16_t> worn_box(Equipslot::Id slot)
        {
            for (const auto& entry : get_equips().slots().get_slots())
                if (entry.equip_slot == slot)
                    return entry.bounds;
            FAIL("missing slot");
            return {};
        }

        Point<int16_t> worn(Equipslot::Id slot) { return middle(worn_box(slot)); }

        static Point<int16_t> middle(const Rectangle<int16_t>& area)
        {
            return {area.get_horizontal().center(), area.get_vertical().center()};
        }

        Rectangle<int16_t> tab_area(size_t tab) const { return buttons.at(BT_TAB + tab)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool active(uint16_t id) const { return buttons.at(id)->is_active(); }
        Button::State state(uint16_t id) const { return buttons.at(id)->get_state(); }
        // Drawn, whether enabled or not; active() is false while disabled.
        bool visible(uint16_t id) const { return buttons.at(id)->is_visible(); }
        int16_t pitch() const { return slot_bounds(2).l() - slot_bounds(1).l(); }

        bool tap(Point<int16_t> at)
        {
            ++press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        bool tap(const Rectangle<int16_t>& target) { return tap(middle(target)); }
        bool tap_button(uint16_t id) { return tap(area(id)); }

        Cursor::State hover(Point<int16_t> at)
        {
            tooltips.clear();
            return send_cursor(false, at).state;
        }

        Cursor::State press(Point<int16_t> at)
        {
            ++press_id;
            return send_cursor(true, at).state;
        }

        void release(Point<int16_t> at) { send_cursor(false, at); }

        // A click: the press picks the icon up and the UI drops it back where it was released.
        void click(Point<int16_t> at)
        {
            dragged.clear();
            press(at);
            release(at);
            REQUIRE(dragged.size() == 1);
            send_icon(*dragged[0], at);
        }

        void render()
        {
            draws.clear();
            rendered_text.clear();
            texture_draws.clear();
            draw_checked(1.0f);
        }

        void scroll_to_end()
        {
            for (int i = 0; i < 200; ++i)
                send_scroll(-1);
        }
    };


    // Picks up the icon in a slot and returns it.
    Icon& grab(Panel& panel, Point<int16_t> at)
    {
        dragged.clear();
        REQUIRE(panel.press(at) == Cursor::GRABBING);
        REQUIRE(dragged.size() == 1);
        panel.release(at);
        return *dragged[0];
    }

    Icon& grab(Panel& panel, int16_t slot) { return grab(panel, panel.center(slot)); }

    std::string tooltip(Panel& panel, Point<int16_t> at)
    {
        panel.hover(at);
        return tooltips.empty() ? std::string() : tooltips.back();
    }

    std::string tooltip(Panel& panel, int16_t slot) { return tooltip(panel, panel.center(slot)); }

    // Records the equip slot an icon was dropped on.
    class DropRecorder : public Icon::Type
    {
    public:
        explicit DropRecorder(std::vector<Equipslot::Id>& log) : log(log) {}
        void drop_on_stage() const override {}
        void drop_on_equips(Equipslot::Id slot) const override { log.push_back(slot); }
        void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}

    private:
        std::vector<Equipslot::Id>& log;
    };

    bool inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& inner)
    {
        return inner.l() >= outer.l() && inner.r() <= outer.r() && inner.t() >= outer.t() && inner.b() <= outer.b();
    }

    // CSS viewports giving the UI sizes every device gets: 800x450, 800x500, 800x600, and a 710x400 phone.
    struct View
    {
        double width, height;
        bool touch;
    };
    constexpr View VIEWS[] = {{640, 360, false}, {640, 400, false}, {640, 480, false}, {568, 320, true}};

    std::string view_name()
    {
        return std::to_string(Constants::viewwidth()) + "x" + std::to_string(Constants::viewheight());
    }

    bool same_color(const Color& a, const Color& b)
    {
        return a.r() == b.r() && a.g() == b.g() && a.b() == b.b() && a.a() == b.a();
    }

    // True when the last render drew glyph filling square, tinted color.
    bool drew_glyph(UIIcons::Glyph glyph, const Rectangle<int16_t>& square, const Color& color)
    {
        const auto before = texture_draws;
        const auto shapes_before = shapes;
        UIIcons::draw_glyph_in(glyph, square, color);
        if (texture_draws.size() == before.size()) return false;
        const size_t id = texture_draws.back().id;
        texture_draws = before;
        shapes = shapes_before;
        return std::any_of(before.begin(), before.end(), [&](const TextureDraw& draw) {
            return draw.id == id && draw.bounds == square && same_color(draw.color, color);
        });
    }

    // Empty equipped slots: TEXT_MUTED at 35 %.
    constexpr Color FAINT = UIStyle::TEXT_MUTED * Color(1.0f, 1.0f, 1.0f, 0.35f);
}

namespace jrc::inventory_commands
{
    using test_support::call;
    using test_support::commands;

    void move(InventoryType::Id tab, int16_t source, int16_t destination) { commands.push_back(call("move", tab, source, destination)); }
    void drop(InventoryType::Id tab, int16_t slot, int32_t quantity) { commands.push_back(call("drop", tab, slot, quantity)); }
    void unequip(int16_t worn, int16_t destination) { commands.push_back(call("unequip", worn, destination)); }
    void use(int16_t slot, int32_t item_id) { commands.push_back(call("use", slot, item_id)); }
    void scroll(int16_t source, Equipslot::Id slot) { commands.push_back(call("scroll", source, slot)); }
    void gather(InventoryType::Id tab) { commands.push_back(call("gather", tab)); }
    void sort(InventoryType::Id tab) { commands.push_back(call("sort", tab)); }
}

// No stocked item is a shop permit, and the test player has no Legendary Spirit.
namespace jrc
{
    using test_support::call;
    using test_support::commands;

    // Pets: the ability the test marks worn per pet ordinal, and the commands the Bag sends.
    std::set<std::pair<size_t, pets::Ability>> worn_pet_abilities;
    void pets::toggle(int16_t slot, int32_t item_id) { commands.push_back(call("toggle_pet", slot, item_id)); }
    bool pets::equipped(const Inventory&, size_t ordinal, pets::Ability ability)
    {
        return worn_pet_abilities.count({ordinal, ability}) > 0;
    }
    void open_pet_ignore(int32_t pet_id) { commands.push_back(call("open_pet_ignore", pet_id)); }
    bool player_shop::permit(int32_t) { return false; }
    void player_shop::start(int32_t item_id) { commands.push_back(call("start_shop", item_id)); }
    void mini_game::play(int32_t item_id) { commands.push_back(call("play", item_id)); }
    void seating::chair(int32_t item_id) { commands.push_back(call("sit", item_id)); }
    bool special_items::spirit() { return false; }
    void special_items::ask_target() { commands.push_back(call("ask_target")); }
    void special_items::enhance(int16_t scroll_slot, InventoryType::Id tab, int16_t target)
    {
        commands.push_back(call("enhance", scroll_slot, tab, target));
    }
}

TEST_CASE("Bag shows its title, mesos, tab item counts, and each tab lists its own items")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    panel.render();
    for (const char* label : {"Bag", "Mesos 1,234,567", "2 / 24", "2", "3", "1", "0"})
        CHECK_MESSAGE(drawn(label), label);
    // Tabs are glyphs, not words.
    for (const char* label : {"Equip", "Use", "Setup", "Etc"})
        CHECK_FALSE_MESSAGE(drawn(label), label);
    CHECK(panel.tab_index() == EQUIP_TAB);
    CHECK(panel.current_tab() == InventoryType::EQUIP);
    // Equipment is inspected by slot, everything else by item.
    CHECK(tooltip(panel, 1) == "equip:1");

    struct Expected { size_t tab; InventoryType::Id type; std::string tip; std::string used; };
    for (const auto& expected : {Expected{USE_TAB, InventoryType::USE, "item:" + std::to_string(RED_POTION), "3 / 24"},
             Expected{SETUP_TAB, InventoryType::SETUP, "item:" + std::to_string(SETUP_ITEM), "1 / 24"},
             Expected{ETC_TAB, InventoryType::ETC, "item:" + std::to_string(ETC_ITEM), "1 / 24"}})
    {
        CAPTURE(expected.tab);
        CHECK(panel.tap(panel.tab_area(expected.tab)));
        CHECK(panel.tab_index() == expected.tab);
        CHECK(panel.current_tab() == expected.type);
        CHECK(tooltip(panel, 1) == expected.tip);
        panel.update();
        panel.render();
        CHECK(drawn(expected.used));
    }

    CHECK(panel.tap(panel.tab_area(CASH_TAB)));
    CHECK(panel.current_tab() == InventoryType::CASH);
    // Empty cells show no tooltip.
    CHECK(tooltip(panel, 1) == "clear");

    // Out of range tabs are ignored; tabs sit in the right pane and are full-size targets.
    panel.show_tab(5);
    CHECK(panel.tab_index() == CASH_TAB);
    for (size_t tab = 0; tab < 5; ++tab)
    {
        CHECK(inside(panel.right_pane(), panel.tab_area(tab)));
        CHECK(panel.tab_area(tab).height() >= Constants::ui_pixels(36));
        CHECK(panel.tab_area(tab).width() >= Constants::ui_pixels(44));
    }
    viewport(800, 600);
}

TEST_CASE("Bag shows the character's level and name above the preview when it has stats")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    StatsEntry entry{};
    entry.name = "berry";
    entry.stats[Maplestat::LEVEL] = 34;
    const CharStats stats(entry);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory, &stats);
    panel.render();
    CHECK(drawn("berry"));
    CHECK(drawn("Lv. 34"));
    // The character's backdrop starts below the two text lines and keeps the column's width and foot.
    const auto preview = panel.get_equips().slots().get_preview();
    const auto figure = panel.figure_area();
    CHECK(figure.t() >= preview.t() + 2 * Constants::ui_pixels(18));
    CHECK(figure.b() == preview.b());
    CHECK(figure.l() == preview.l());
    CHECK(figure.r() == preview.r());
    CHECK(figure.height() * 2 >= preview.height());

    // Without stats there is no text and the backdrop fills the column.
    Panel anonymous(inventory);
    anonymous.render();
    CHECK_FALSE(drawn("berry"));
    CHECK(anonymous.figure_area() == anonymous.get_equips().slots().get_preview());
    viewport(800, 600);
}

TEST_CASE("Switching tabs drops any drag, clears the tooltip and starts at the top of the new tab")
{
    Assets assets;
    reset_doubles();
    viewport(568, 320, true);
    Inventory inventory;
    stock(inventory, 96);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);
    panel.scroll_to_end();
    REQUIRE(panel.first_row() > 0);

    const auto cancels = cancelled_drags;
    tooltips.clear();
    panel.show_tab(ETC_TAB);
    CHECK(cancelled_drags == cancels + 1);
    CHECK(panel.first_row() == 0);
    CHECK(!tooltips.empty());
    CHECK(tooltips.back() == "clear");
    viewport(800, 600);
}

TEST_CASE("The grid's five columns fill the right pane and scroll within its rows at every view")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory, 96);
    inventory.add_item(InventoryType::USE, 96, RED_POTION, false, -1, 5, "", 0);
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(view_name());
        Panel panel(inventory);
        panel.show_tab(USE_TAB);
        panel.update();
        panel.render();

        const auto right = panel.right_pane();
        CHECK(panel.columns() == 5);
        REQUIRE(panel.visible_rows() >= 3);
        for (int16_t slot = 1; slot <= 96; ++slot)
        {
            const auto box = panel.slot_bounds(slot);
            if (box.empty()) continue;
            CAPTURE(slot);
            CHECK(box.width() == box.height());
            CHECK(box.width() >= 36);
            CHECK(inside(right, box));
            CHECK(box.b() <= panel.footer_area().t());
            CHECK(panel.slot_at(panel.center(slot)) == slot);
        }
        // Five square cells per row fill at least 90% of the pane; the sixth starts the next row.
        CHECK(panel.slot_bounds(5).t() == panel.slot_bounds(1).t());
        CHECK(panel.slot_bounds(6).t() > panel.slot_bounds(1).t());
        CHECK(panel.slot_bounds(6).l() == panel.slot_bounds(1).l());
        CHECK((panel.slot_bounds(5).r() - panel.slot_bounds(1).l()) * 10 >= right.width() * 9);
        // The rows reach to within one row of the footer.
        const auto last = panel.slot_bounds(static_cast<int16_t>(panel.visible_rows() * 5));
        CHECK(panel.footer_area().t() - last.b() < panel.pitch() + Constants::ui_pixels(8));
        CHECK(panel.scroll_area().l() > panel.slot_bounds(5).r());
        CHECK(inside(right, panel.scroll_area()));

        // Wheel scrolling stops at both ends of the 20 rows.
        const size_t max_first = 20 - panel.visible_rows();
        panel.send_scroll(1);
        CHECK(panel.first_row() == 0);
        panel.scroll_to_end();
        CHECK(panel.first_row() == max_first);
        CHECK_FALSE(panel.slot_bounds(96).empty());
        CHECK(panel.slot_bounds(97).empty());
        CHECK(tooltip(panel, 96) == "item:" + std::to_string(RED_POTION));
        if (max_first > 0)
            CHECK(panel.slot_bounds(1).empty());
        panel.send_scroll(1);
        CHECK(panel.first_row() == (max_first > 0 ? max_first - 1 : 0));

        // Footer: Sort after the used chip, Gather at the right edge, both inside the pane without overlapping.
        const auto footer = panel.footer_area();
        const auto gather = panel.area(Panel::BT_GATHER), sort = panel.area(Panel::BT_SORT);
        CHECK(footer.height() >= Constants::ui_pixels(view.touch ? 44 : 36));
        CHECK(inside(right, footer));
        CHECK(inside(footer, gather));
        CHECK(inside(footer, sort));
        CHECK(gather.r() == footer.r());
        CHECK(sort.r() < gather.l());
        CHECK(sort.width() >= Constants::ui_pixels(view.touch ? 44 : 36));
        CHECK(drawn("4 / 96"));
        snapshot(artifact("bag-" + view_name() + ".ppm"), Constants::viewwidth(), Constants::viewheight());
    }
    viewport(800, 600);
}

TEST_CASE("The scroll bar jumps to the pressed row and a grid that fits has no bar")
{
    Assets assets;
    reset_doubles();
    viewport(568, 320, true);
    Inventory inventory;
    stock(inventory, 96);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);
    const size_t max_first = 20 - panel.visible_rows();
    const auto bar = panel.scroll_area();
    const Point<int16_t> top(bar.get_horizontal().center(), static_cast<int16_t>(bar.t() + 1));
    const Point<int16_t> bottom(bar.get_horizontal().center(), static_cast<int16_t>(bar.b() - 1));

    ++press_id;
    CHECK(panel.send_cursor(true, bottom).handled);
    CHECK(panel.first_row() == max_first);
    CHECK(panel.send_cursor(true, top).handled);
    CHECK(panel.first_row() == 0);
    // Releasing outside the window ends the drag.
    CHECK(panel.remove_cursor(true, bottom + Point<int16_t>(0, 40)));
    CHECK(panel.first_row() == max_first);
    CHECK_FALSE(panel.remove_cursor(false, {0, 0}));

    Inventory small;
    stock(small, 8);
    Panel fitting(small);
    CHECK_FALSE(fitting.send_cursor(true, Panel::middle(fitting.scroll_area())).handled);
    viewport(800, 600);
}

TEST_CASE("Hovering an item shows its tooltip while gaps and empty cells clear it")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    CHECK(panel.hover(panel.center(1)) == Cursor::CANGRAB);
    CHECK(tooltips == std::vector<std::string>{"item:" + std::to_string(RED_POTION)});
    CHECK(tooltip(panel, 2) == "item:" + std::to_string(SINGLE_POTION));
    CHECK(tooltip(panel, 4) == "clear");

    const auto first = panel.slot_bounds(1);
    CHECK(tooltip(panel, Point<int16_t>(static_cast<int16_t>(first.r() + 2), first.get_vertical().center())) == "clear");
    CHECK(tooltip(panel, Point<int16_t>(first.l(), static_cast<int16_t>(first.t() - 2))) == "clear");
    CHECK(tooltip(panel, Point<int16_t>(0, 0)) == "clear");

    // Touch taps need a clickable cursor to reach the slot.
    viewport(568, 320, true);
    Panel compact(inventory);
    compact.show_tab(USE_TAB);
    CHECK(compact.hover(compact.center(1)) == Cursor::CANCLICK);
    viewport(800, 600);
}

TEST_CASE("Double click uses potions, equips gear, unequips worn items, and ignores scrolls and gaps")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);

    // Equip tab: the equip request is validated by the player.
    panel.doubleclick(panel.center(1));
    REQUIRE(equips.size() == 1);
    CHECK(equips[0] == std::make_pair<int16_t, Equipslot::Id>(1, Equipslot::TOP));
    CHECK(commands.empty());

    // Worn items go back to the first free bag slot.
    panel.doubleclick(panel.worn(Equipslot::TOP));
    CHECK(commands == std::vector<std::string>{call("unequip", Equipslot::TOP, 3)});

    commands.clear();
    panel.show_tab(USE_TAB);
    panel.doubleclick(panel.center(1));
    CHECK(commands == std::vector<std::string>{call("use", 1, RED_POTION)});

    // Scrolls are applied by dragging them onto equipment; empty cells and gaps do nothing.
    commands.clear();
    panel.doubleclick(panel.center(3));
    panel.doubleclick(panel.center(4));
    panel.doubleclick(panel.worn(Equipslot::PANTS));
    panel.doubleclick({0, 0});
    CHECK(commands.empty());

    panel.show_tab(ETC_TAB);
    panel.doubleclick(panel.center(1));
    CHECK(commands.empty());
    CHECK(equips.size() == 1);
    viewport(800, 600);
}

TEST_CASE("A double click's second press does not hit the popup and the double click runs the action once")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    // The first click opens the popup; the second press lands on the same point.
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    panel.press(panel.center(1));
    CHECK(commands.empty());
    CHECK(panel.popup_open());
    panel.doubleclick(panel.center(1));
    CHECK_FALSE(panel.popup_open());
    CHECK(commands == std::vector<std::string>{call("use", 1, RED_POTION)});

    // A double click elsewhere while another item's popup is open does nothing.
    commands.clear();
    panel.click(panel.center(2));
    panel.doubleclick(panel.center(1));
    CHECK(commands.empty());
    CHECK(panel.popup_open());
    viewport(800, 600);
}

TEST_CASE("Dragging an item to another cell moves it and invalid targets do nothing")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    CHECK(panel.press(panel.center(5)) != Cursor::GRABBING);
    CHECK(dragged.empty());

    const Icon& icon = grab(panel, 1);
    panel.send_icon(icon, panel.center(5));
    CHECK(commands == std::vector<std::string>{call("move", InventoryType::USE, 1, 5)});
    CHECK_FALSE(panel.popup_open());

    // The gap and outside the grid do nothing; another item's icon dropped on a slot does not open the popup.
    commands.clear();
    panel.send_icon(icon, {static_cast<int16_t>(panel.slot_bounds(1).r() + 2), panel.center(1).y()});
    panel.send_icon(icon, {0, 0});
    panel.send_icon(icon, panel.center(2));
    CHECK(commands == std::vector<std::string>{call("move", InventoryType::USE, 1, 2)});
    CHECK_FALSE(panel.popup_open());

    // The icon cannot cross inventory types.
    commands.clear();
    icon.drop_on_items(InventoryType::ETC, Equipslot::NONE, 5, false);
    CHECK(commands.empty());
    viewport(800, 600);
}

TEST_CASE("Dragged items bind to quick slots by item and only for usable tabs")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    panel.show_tab(USE_TAB);
    auto mapping = grab(panel, 1).get_key_mapping();
    CHECK(mapping.type == KeyType::ITEM);
    CHECK(mapping.action == RED_POTION);
    panel.show_tab(SETUP_TAB);
    mapping = grab(panel, 1).get_key_mapping();
    CHECK(mapping.type == KeyType::ITEM);
    CHECK(mapping.action == SETUP_ITEM);

    panel.show_tab(ETC_TAB);
    CHECK(grab(panel, 1).get_key_mapping().type == KeyType::NONE);
    panel.show_tab(EQUIP_TAB);
    CHECK(grab(panel, 1).get_key_mapping().type == KeyType::NONE);
    viewport(800, 600);
}

TEST_CASE("Dragging gear or scrolls onto the equipped slots equips or scrolls only matching slots")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    const Icon& gear = grab(panel, 1);
    panel.send_icon(gear, panel.worn(Equipslot::TOP));
    REQUIRE(equips.size() == 1);
    CHECK(equips[0] == std::make_pair<int16_t, Equipslot::Id>(1, Equipslot::TOP));
    // A top cannot go in the weapon slot.
    panel.send_icon(gear, panel.worn(Equipslot::WEAPON));
    CHECK(equips.size() == 1);
    CHECK(commands.empty());

    panel.show_tab(USE_TAB);
    panel.send_icon(grab(panel, 3), panel.worn(Equipslot::TOP));
    CHECK(commands == std::vector<std::string>{call("scroll", 3, Equipslot::TOP)});

    panel.show_tab(ETC_TAB);
    commands.clear();
    panel.send_icon(grab(panel, 1), panel.worn(Equipslot::TOP));
    CHECK(commands.empty());
    CHECK(equips.size() == 1);

    // Every equipped slot receives drops; the preview and outside do not.
    std::vector<Equipslot::Id> log;
    const Icon recorder(std::make_unique<DropRecorder>(log), Texture(), 1);
    panel.send_icon(recorder, panel.worn(Equipslot::SHOES));
    panel.send_icon(recorder, panel.worn(Equipslot::RING3));
    panel.send_icon(recorder, panel.get_equips().slots().get_preview().getlt());
    REQUIRE(log.size() == 2);
    CHECK(log[0] == Equipslot::SHOES);
    CHECK(log[1] == Equipslot::RING3);
    viewport(800, 600);
}

TEST_CASE("Dropping a stack on the map asks how many and cancel or invalid counts drop nothing")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);
    const Icon& stack = grab(panel, 1);

    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    stack.drop_on_stage();
    auto prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    REQUIRE(focused_field);
    CHECK(commands.empty());

    prompt->send_key(0, true, true);
    CHECK_FALSE(prompt->is_active());
    CHECK(commands.empty());

    stack.drop_on_stage();
    prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    for (const std::string count : std::vector<std::string>{"0", std::to_string(STACK + 1), "abc", "-3"})
    {
        CAPTURE(count);
        focused_field->change_text(count);
        prompt->send_key(KeyAction::RETURN, true, false);
        CHECK(commands.empty());
        CHECK(prompt->is_active());
    }

    focused_field->change_text("7");
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(prompt->is_active());
    CHECK(commands == std::vector<std::string>{call("drop", InventoryType::USE, 1, 7)});
    viewport(800, 600);
}

TEST_CASE("Dropping a single item, equipment, or worn item on the map needs no prompt")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);

    grab(panel, 1).drop_on_stage();
    CHECK(commands == std::vector<std::string>{call("drop", InventoryType::EQUIP, 1, 1)});

    commands.clear();
    grab(panel, panel.worn(Equipslot::TOP)).drop_on_stage();
    CHECK(commands == std::vector<std::string>{call("unequip", Equipslot::TOP, 0)});

    commands.clear();
    panel.show_tab(USE_TAB);
    grab(panel, 2).drop_on_stage();
    CHECK(commands == std::vector<std::string>{call("drop", InventoryType::USE, 2, 1)});
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    viewport(800, 600);
}

TEST_CASE("Clicking a stack opens its popup with Use and Drop, and Use sends the item once")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    CHECK_FALSE(panel.popup_open());
    CHECK_FALSE(panel.active(Panel::BT_DROP));
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    CHECK(panel.selection().tab == InventoryType::USE);
    CHECK(panel.selection().slot == 1);
    CHECK(tooltips.back() == "clear");

    // The card covers the right half; the bag's own controls under it are off.
    const auto bounds = Constants::usable_ui();
    const auto card = panel.item_card().bounds();
    CHECK(card.l() >= bounds.get_horizontal().center());
    CHECK(inside(bounds, card));
    CHECK_FALSE(panel.comparing());
    for (uint16_t id : std::initializer_list<uint16_t>{Panel::BT_GATHER, Panel::BT_SORT, static_cast<uint16_t>(Panel::BT_TAB + USE_TAB)})
        CHECK_FALSE(panel.active(id));
    for (uint16_t id : {Panel::BT_DROP, Panel::BT_ACTION, Panel::BT_CLOSE_ITEM})
    {
        CHECK(panel.active(id));
        CHECK(inside(card, panel.area(id)));
    }
    // Equal-width buttons: Use (primary) on the right of Drop.
    CHECK(panel.area(Panel::BT_ACTION).l() > panel.area(Panel::BT_DROP).r());
    CHECK(std::abs(panel.area(Panel::BT_ACTION).width() - panel.area(Panel::BT_DROP).width()) <= 1);

    panel.render();
    for (const std::string text : {ItemData::get(RED_POTION).get_name(), std::to_string(STACK),
             std::string("Use"), std::string("Drop")})
        CHECK_MESSAGE(drawn(text), text);
    // Potions have no requirement rows and no note.
    CHECK_FALSE(drawn("Req. Level"));
    CHECK_FALSE(drawn("Equipped"));

    // Hovering and wheel input under the popup do nothing.
    tooltips.clear();
    panel.send_cursor(false, panel.center(2));
    CHECK(std::find(tooltips.begin(), tooltips.end(), "item:" + std::to_string(SINGLE_POTION)) == tooltips.end());
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 0);

    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK_FALSE(panel.popup_open());
    CHECK(commands == std::vector<std::string>{call("use", 1, RED_POTION)});
    CHECK(panel.active(Panel::BT_GATHER));
    CHECK(panel.active(Panel::BT_TAB + USE_TAB));
    viewport(800, 600);
}

TEST_CASE("Dropping a stack from its popup goes through the quantity prompt and a single item drops at once")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    // Etc stacks have only Drop.
    panel.show_tab(ETC_TAB);
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    CHECK_FALSE(panel.active(Panel::BT_ACTION));
    CHECK(inside(panel.item_card().bounds(), panel.area(Panel::BT_DROP)));
    CHECK(panel.tap_button(Panel::BT_DROP));
    CHECK_FALSE(panel.popup_open());
    CHECK(commands.empty());
    auto prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    REQUIRE(focused_field);
    focused_field->change_text(std::to_string(ETC_STACK + 1));
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.empty());
    focused_field->change_text("4");
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK(commands == std::vector<std::string>{call("drop", InventoryType::ETC, 1, 4)});

    // A single potion drops without a prompt.
    commands.clear();
    prompt->deactivate();
    panel.show_tab(USE_TAB);
    panel.click(panel.center(2));
    CHECK(panel.tap_button(Panel::BT_DROP));
    CHECK(commands == std::vector<std::string>{call("drop", InventoryType::USE, 2, 1)});
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>()->is_active());
    viewport(800, 600);
}

TEST_CASE("Popup actions follow the item type - scrolls only drop and chairs sit")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    panel.show_tab(USE_TAB);
    panel.click(panel.center(3));
    REQUIRE(panel.popup_open());
    CHECK_FALSE(panel.active(Panel::BT_ACTION));
    CHECK(panel.active(Panel::BT_DROP));
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.popup_open());
    CHECK(panel.is_active());

    panel.show_tab(SETUP_TAB);
    panel.click(panel.center(1));
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK(commands == std::vector<std::string>{call("sit", SETUP_ITEM)});
    viewport(800, 600);
}

TEST_CASE("A cash effect item's popup offers Effect and other cash items offer nothing")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    inventory.add_item(InventoryType::CASH, 1, 5010000, true, -1, 1, "", 0);
    // A hair coupon: neither an effect item, a pet nor a shop permit.
    inventory.add_item(InventoryType::CASH, 2, 5150000, true, -1, 1, "", 0);
    Panel panel(inventory);

    panel.show_tab(CASH_TAB);
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    panel.render();
    CHECK(drawn("Effect"));
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK(commands == std::vector<std::string>{call("set_item_effect", 5010000)});

    commands.clear();
    panel.doubleclick(panel.center(1));
    CHECK(commands == std::vector<std::string>{call("set_item_effect", 5010000)});

    commands.clear();
    panel.click(panel.center(2));
    REQUIRE(panel.popup_open());
    CHECK_FALSE(panel.active(Panel::BT_ACTION));
    panel.doubleclick(panel.center(2));
    CHECK(commands.empty());
    viewport(800, 600);
}

TEST_CASE("An equippable item's popup offers Equip and shows the worn item's card for comparison")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);

    // The weapon slot is empty: no comparison.
    panel.click(panel.center(2));
    REQUIRE(panel.popup_open());
    CHECK_FALSE(panel.comparing());
    panel.tap_button(Panel::BT_CLOSE_ITEM);
    CHECK_FALSE(panel.popup_open());

    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    REQUIRE(panel.comparing());
    const auto bounds = Constants::usable_ui();
    CHECK(panel.compare_card().bounds().r() <= bounds.get_horizontal().center());
    CHECK_FALSE(panel.compare_card().bounds().overlaps(panel.item_card().bounds()));
    panel.render();
    for (const std::string text : {ItemData::get(TOP).get_name(), ItemData::get(WORN_TOP).get_name(),
             std::string("Equipped"), std::string("Top"), std::string("Equip")})
        CHECK_MESSAGE(drawn(text), text);

    // Tapping inside the comparison card keeps the popup; outside both cards closes it.
    CHECK(panel.tap(Panel::middle(panel.compare_card().bounds())));
    CHECK(panel.popup_open());
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK_FALSE(panel.popup_open());
    REQUIRE(equips.size() == 1);
    CHECK(equips[0] == std::make_pair<int16_t, Equipslot::Id>(1, Equipslot::TOP));

    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    panel.tap(Point<int16_t>(static_cast<int16_t>(bounds.get_horizontal().center()), bounds.b() - 2));
    CHECK_FALSE(panel.popup_open());
    CHECK(equips.size() == 1);
    viewport(800, 600);
}

TEST_CASE("A worn item's popup offers Unequip into a free slot, disabled when the bag is full")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);

    panel.click(panel.worn(Equipslot::TOP));
    REQUIRE(panel.popup_open());
    CHECK(panel.selection().tab == InventoryType::EQUIPPED);
    CHECK_FALSE(panel.comparing());
    panel.render();
    CHECK(drawn("Unequip"));
    CHECK(drawn("Equipped"));
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK(commands == std::vector<std::string>{call("unequip", Equipslot::TOP, 3)});

    // Drop unequips to the map.
    commands.clear();
    panel.click(panel.worn(Equipslot::TOP));
    CHECK(panel.tap_button(Panel::BT_DROP));
    CHECK(commands == std::vector<std::string>{call("unequip", Equipslot::TOP, 0)});

    // A full bag disables Unequip; pressing it keeps the popup and sends nothing.
    Inventory full;
    stock(full, 2);
    dress(full);
    Panel crowded(full);
    commands.clear();
    crowded.click(crowded.worn(Equipslot::TOP));
    CHECK(crowded.state(Panel::BT_ACTION) == Button::DISABLED);
    crowded.tap_button(Panel::BT_ACTION);
    CHECK(commands.empty());
    CHECK(crowded.popup_open());
    CHECK(crowded.state(Panel::BT_ACTION) == Button::DISABLED);
    viewport(800, 600);
}

TEST_CASE("The popup closes with its item, follows count changes, and Escape closes the popup before the bag")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    panel.click(panel.center(1));
    inventory.modify(InventoryType::USE, 1, Inventory::CHANGECOUNT, 12, Inventory::MOVE_INTERNAL);
    panel.modify(InventoryType::USE, 1, Inventory::CHANGECOUNT, 12);
    panel.update();
    panel.render();
    CHECK(panel.popup_open());
    CHECK(drawn("12"));

    inventory.modify(InventoryType::USE, 1, Inventory::REMOVE, 0, Inventory::MOVE_INTERNAL);
    panel.modify(InventoryType::USE, 1, Inventory::REMOVE, 0);
    panel.update();
    CHECK_FALSE(panel.popup_open());

    panel.click(panel.center(2));
    REQUIRE(panel.popup_open());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.popup_open());
    CHECK(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
    viewport(800, 600);
}

TEST_CASE("Popup cards and buttons fit the window and keep touch targets on a phone")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(view_name());
        Panel panel(inventory);
        panel.click(panel.center(1));
        REQUIRE(panel.comparing());
        // The popup stays on the window's body.
        const auto bounds = panel.body();
        const auto card = panel.item_card().bounds();
        CHECK(inside(bounds, card));
        CHECK(inside(bounds, panel.compare_card().bounds()));
        CHECK_FALSE(card.overlaps(panel.compare_card().bounds()));
        for (uint16_t id : {Panel::BT_DROP, Panel::BT_ACTION})
        {
            CHECK(inside(card, panel.area(id)));
            CHECK(panel.area(id).height() >= Constants::ui_pixels(view.touch ? 44 : 36));
        }
        // Equal-width action row across the card, below the close button.
        CHECK(std::abs(panel.area(Panel::BT_DROP).width() - panel.area(Panel::BT_ACTION).width()) <= 1);
        CHECK((panel.area(Panel::BT_ACTION).r() - panel.area(Panel::BT_DROP).l()) * 10 >= card.width() * 8);
        CHECK(panel.area(Panel::BT_CLOSE_ITEM).height() >= Constants::ui_pixels(44) - 1);
        CHECK(inside(card, panel.area(Panel::BT_CLOSE_ITEM)));
        CHECK(panel.area(Panel::BT_CLOSE_ITEM).b() < panel.area(Panel::BT_DROP).t());
        panel.render();
        for (const std::string text : {std::string("Top"), std::string("Equipped")})
            CHECK_MESSAGE(drawn(text), text);
        snapshot(artifact("bag-popup-" + view_name() + ".ppm"), Constants::viewwidth(), Constants::viewheight());
    }
    viewport(800, 600);
}

TEST_CASE("Gather and Sort buttons send their request for the current tab and only one is enabled")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    // Both show; Sort waits for Gather and pressing it early sends nothing.
    CHECK(panel.active(Panel::BT_GATHER));
    CHECK(panel.visible(Panel::BT_SORT));
    CHECK_FALSE(panel.active(Panel::BT_SORT));
    panel.tap_button(Panel::BT_SORT);
    CHECK(commands.empty());
    CHECK(panel.tap_button(Panel::BT_GATHER));
    CHECK(commands == std::vector<std::string>{call("gather", InventoryType::USE)});

    panel.enable_sort();
    CHECK(panel.active(Panel::BT_SORT));
    CHECK(panel.visible(Panel::BT_GATHER));
    CHECK_FALSE(panel.active(Panel::BT_GATHER));
    commands.clear();
    panel.tap_button(Panel::BT_GATHER);
    CHECK(commands.empty());
    CHECK(panel.tap_button(Panel::BT_SORT));
    CHECK(commands == std::vector<std::string>{call("sort", InventoryType::USE)});

    // The popup hides both and closing it brings Sort back.
    panel.click(panel.center(1));
    CHECK_FALSE(panel.visible(Panel::BT_SORT));
    CHECK_FALSE(panel.visible(Panel::BT_GATHER));
    panel.tap_button(Panel::BT_CLOSE_ITEM);
    CHECK(panel.active(Panel::BT_SORT));

    // Changing tab goes back to Gather.
    panel.show_tab(ETC_TAB);
    CHECK(panel.active(Panel::BT_GATHER));
    CHECK_FALSE(panel.active(Panel::BT_SORT));
    commands.clear();
    panel.tap_button(Panel::BT_GATHER);
    CHECK(commands == std::vector<std::string>{call("gather", InventoryType::ETC)});
    viewport(800, 600);
}

TEST_CASE("Inventory packets only mark the bag and icons and counts load in update")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    inventory.add_item(InventoryType::USE, 5, SINGLE_POTION, false, -1, 1, "", 0);
    panel.modify(InventoryType::USE, 5, Inventory::ADD, 0);
    CHECK(tooltip(panel, 5) == "clear");
    const auto cancels = cancelled_drags;
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    CHECK(tooltip(panel, 5) == "item:" + std::to_string(SINGLE_POTION));
    panel.render();
    CHECK(drawn("4 / 24"));

    // A change in another tab does not touch this one, but its count follows.
    inventory.add_item(InventoryType::ETC, 6, ETC_ITEM, false, -1, 1, "", 0);
    panel.modify(InventoryType::ETC, 6, Inventory::ADD, 0);
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    panel.render();
    CHECK(drawn("2"));
    panel.show_tab(ETC_TAB);
    CHECK(tooltip(panel, 6) == "item:" + std::to_string(ETC_ITEM));

    // Invalid slots are ignored.
    const auto after_tab = cancelled_drags;
    panel.modify(InventoryType::ETC, 0, Inventory::ADD, 0);
    panel.modify(InventoryType::ETC, -3, Inventory::REMOVE, 0);
    panel.update();
    CHECK(cancelled_drags == after_tab);
    viewport(800, 600);
}

TEST_CASE("Equipment layout places 18 unique slots in two columns on each side of a preview")
{
    const Rectangle<int16_t> areas[] = {{10, 534, 100, 340}, {10, 634, 100, 640}};
    for (bool cash : {false, true})
        for (const auto& area : areas)
        {
            CAPTURE(area.height());
            const EquipInventoryLayout layout(area, CELL, GAP,
                cash ? EquipInventoryLayout::CASH : EquipInventoryLayout::NORMAL);
            const auto& slots = layout.get_slots();
            REQUIRE(slots.size() == 18);

            std::set<int> equip, left_columns, right_columns;
            for (const auto& slot : slots)
            {
                CAPTURE(slot.equip_slot);
                CHECK(equip.insert(slot.equip_slot).second);
                CHECK(slot.inventory_slot == slot.equip_slot + (cash ? 100 : 0));
                CHECK(slot.bounds.width() == CELL);
                CHECK(area.contains(slot.bounds.getlt()));
                CHECK(area.contains(slot.bounds.getrb()));
                CHECK(slot.bounds.contains(slot.icon_position() + Point<int16_t>(32, 32)));
                CHECK(layout.slot_at(Panel::middle(slot.bounds)) == &slot);
                (slot.bounds.l() < area.get_horizontal().center() ? left_columns : right_columns).insert(slot.bounds.l());
                for (const auto& other : slots)
                    if (&other != &slot)
                        CHECK_FALSE(slot.bounds.overlaps(other.bounds));
                CHECK_FALSE(slot.bounds.overlaps(layout.get_preview()));
            }
            CHECK(left_columns.size() == 2);
            CHECK(right_columns.size() == 2);
            CHECK(layout.get_preview().width() >= CELL);
            // The five rows spread over the whole height of a tall area.
            const auto [top, bottom] = std::minmax_element(slots.begin(), slots.end(),
                [](const auto& a, const auto& b) { return a.bounds.t() < b.bounds.t(); });
            CHECK(top->bounds.t() == area.t());
            CHECK(bottom->bounds.b() == area.b());
        }

    // A short area keeps one pitch between rows.
    const EquipInventoryLayout tight({0, 400, 0, 200}, CELL, GAP, EquipInventoryLayout::NORMAL);
    CHECK(tight.get_slots()[1].bounds.t() - tight.get_slots()[0].bounds.t() == CELL + GAP);

    // Points between slots miss; too narrow an area has no preview.
    const EquipInventoryLayout layout({0, 400, 0, 220}, CELL, GAP, EquipInventoryLayout::NORMAL);
    const auto& first = layout.get_slots().front();
    CHECK(layout.slot_at({static_cast<int16_t>(first.bounds.r() + GAP / 2), first.bounds.get_vertical().center()}) == nullptr);
    CHECK(layout.slot_at({-1, -1}) == nullptr);
    CHECK(EquipInventoryLayout({0, 200, 0, 220}, CELL, GAP, EquipInventoryLayout::NORMAL).get_preview().empty());
}

TEST_CASE("Worn items show their tooltip and empty slots and gaps clear it")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);

    CHECK(panel.hover(panel.worn(Equipslot::TOP)) == Cursor::CANGRAB);
    CHECK(tooltips == std::vector<std::string>{"equip:5"});
    CHECK(tooltip(panel, panel.worn(Equipslot::PANTS)) == "clear");
    // The normal cap slot is empty; the cash cap lives on the cash layer.
    CHECK(tooltip(panel, panel.worn(Equipslot::CAP)) == "clear");
    viewport(800, 600);
}

TEST_CASE("The Equipment | Cash switch swaps the equipped slots to the cash layer and back on the next update")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);
    panel.render();
    CHECK(drawn("Equipment"));
    CHECK(drawn("Cash"));
    CHECK_FALSE(panel.get_equips().showing_cash());

    // Tapping the selected segment changes nothing.
    const auto cancels = cancelled_drags;
    CHECK(panel.tap(panel.layer_bounds(0)));
    panel.update();
    CHECK_FALSE(panel.get_equips().showing_cash());
    CHECK(cancelled_drags == cancels);

    CHECK(panel.tap(panel.layer_bounds(1)));
    CHECK(panel.get_equips().showing_cash());
    panel.update();
    CHECK(cancelled_drags > cancels);
    CHECK(tooltip(panel, panel.worn(Equipslot::CAP)) == "equip:101");
    CHECK(tooltip(panel, panel.worn(Equipslot::TOP)) == "clear");
    CHECK(panel.get_equips().slots().get_slots().front().inventory_slot == 101);
    CHECK(panel.tap(panel.layer_bounds(1)));
    CHECK(panel.get_equips().showing_cash());

    CHECK(panel.tap(panel.layer_bounds(0)));
    panel.update();
    CHECK_FALSE(panel.get_equips().showing_cash());
    CHECK(tooltip(panel, panel.worn(Equipslot::TOP)) == "equip:5");

    // Under the popup the switch is out of reach.
    panel.click(panel.worn(Equipslot::TOP));
    REQUIRE(panel.popup_open());
    panel.tap(panel.layer_bounds(1));
    CHECK_FALSE(panel.get_equips().showing_cash());
    viewport(800, 600);
}

TEST_CASE("Hovered items and worn slots are marked on desktop only, and the mark clears when the cursor leaves")
{
    Assets assets;
    reset_doubles();
    viewport(640, 360);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);
    // Outlines are drawn as one shape covering the slot.
    const auto marks = [](Panel& target, const Rectangle<int16_t>& box) {
        shapes.clear();
        target.render();
        return std::count(shapes.begin(), shapes.end(), box);
    };
    const auto first = panel.slot_bounds(1), top = panel.worn_box(Equipslot::TOP);
    CHECK(marks(panel, first) == 0);
    panel.hover(panel.center(1));
    CHECK(marks(panel, first) == 1);
    // Empty cells are not marked and moving to one clears the mark.
    panel.hover(panel.center(5));
    CHECK(marks(panel, first) == 0);
    CHECK(marks(panel, panel.slot_bounds(5)) == 0);
    panel.hover(panel.worn(Equipslot::TOP));
    CHECK(marks(panel, top) == 1);
    panel.remove_cursor(false, {0, 0});
    CHECK(marks(panel, top) == 0);

    // Touch has no hover.
    viewport(568, 320, true);
    Panel touch(inventory);
    touch.hover(touch.center(1));
    CHECK(marks(touch, touch.slot_bounds(1)) == 0);
    viewport(800, 600);
}

TEST_CASE("Equipped changes refresh the worn icons on the next update only for item moves")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    const auto top = panel.worn(Equipslot::TOP);
    CHECK(tooltip(panel, top) == "clear");

    inventory.add_item(InventoryType::EQUIPPED, Equipslot::TOP, WORN_TOP, false, -1, 1, "", 0);
    panel.get_equips().modify(Equipslot::TOP, Inventory::CHANGECOUNT, 1);
    panel.update();
    CHECK(tooltip(panel, top) == "clear");

    panel.get_equips().modify(Equipslot::TOP, Inventory::ADD, 0);
    CHECK(tooltip(panel, top) == "clear");
    const auto cancels = cancelled_drags;
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    CHECK(tooltip(panel, top) == "equip:5");
    viewport(800, 600);
}

TEST_CASE("The switch, equipped slots and character column fill the left pane without overlaps at every view")
{
    Assets assets;
    reset_doubles();
    StatsEntry entry{};
    entry.name = "berry";
    entry.stats[Maplestat::LEVEL] = 34;
    const CharStats stats(entry);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(view_name());
        Panel panel(inventory, &stats);
        panel.render();
        CHECK(drawn("Lv. 34"));
        CHECK(drawn("berry"));

        const auto left = panel.left_pane();
        CHECK(left.r() <= panel.right_pane().l());
        CHECK(left.width() > panel.right_pane().width());
        // The switch spans the top of the pane in three equal segments.
        const auto equipment = panel.layer_bounds(0), cash = panel.layer_bounds(1), pet = panel.layer_bounds(2);
        CHECK(inside(left, equipment));
        CHECK(inside(left, cash));
        CHECK(inside(left, pet));
        CHECK(equipment.height() >= Constants::ui_pixels(view.touch ? 44 : 32));
        CHECK(cash.l() >= equipment.r());
        CHECK(pet.l() >= cash.r());
        CHECK(std::abs(cash.width() - equipment.width()) <= 1);
        CHECK(std::abs(pet.width() - equipment.width()) <= 1);

        // Square slots of one size inside the pane, below the switch, overlapping nothing.
        const auto& slots = panel.get_equips().slots().get_slots();
        const auto preview = panel.get_equips().slots().get_preview();
        REQUIRE(slots.size() == 18);
        REQUIRE_FALSE(preview.empty());
        // Worn slots are the size of the bag grid's cells.
        const int cell = slots.front().bounds.width();
        CHECK(cell == panel.slot_bounds(1).width());
        CHECK(cell == panel.slot_bounds(1).height());
        int top = preview.t(), bottom = preview.b(), l = preview.l(), r = preview.r();
        for (const auto& slot : slots)
        {
            CAPTURE(slot.equip_slot);
            CHECK(slot.bounds.width() == cell);
            CHECK(slot.bounds.height() == cell);
            CHECK(cell >= 36);
            CHECK(inside(left, slot.bounds));
            CHECK(slot.bounds.t() > equipment.b());
            CHECK_FALSE(slot.bounds.overlaps(preview));
            for (const auto& other : slots)
                if (&other != &slot) CHECK_FALSE(slot.bounds.overlaps(other.bounds));
            top = std::min<int>(top, slot.bounds.t());
            bottom = std::max<int>(bottom, slot.bounds.b());
            l = std::min<int>(l, slot.bounds.l());
            r = std::max<int>(r, slot.bounds.r());
        }
        // The character column spans the slot rows, at least two slots wide, between two columns on each side.
        CHECK(preview.t() == top);
        CHECK(preview.b() == bottom);
        CHECK(preview.width() >= 2 * cell);
        CHECK(preview.t() > equipment.b());
        // The block (switch, slots and column) fills the pane: 85% of its height and 90% of its width.
        CHECK((bottom - equipment.t()) * 100 >= left.height() * 85);
        CHECK((r - l) * 10 >= left.width() * 9);
        CHECK(equipment.l() == l);
        CHECK(pet.r() == r);
        snapshot(artifact("bag-equips-" + view_name() + ".ppm"), Constants::viewwidth(), Constants::viewheight());
    }
    viewport(800, 600);
}

TEST_CASE("Each equipment slot shows its item type's glyph and only the four rings share one")
{
    using UIIcons::Glyph;
    const EquipInventoryLayout layout({0, 400, 0, 240}, CELL, GAP, EquipInventoryLayout::NORMAL);
    std::map<Glyph, int> uses;
    std::map<Equipslot::Id, Glyph> by_slot;
    for (const auto& slot : layout.get_slots())
    {
        CAPTURE(slot.equip_slot);
        CHECK((slot.glyph < Glyph::COUNT));
        ++uses[slot.glyph];
        by_slot[slot.equip_slot] = slot.glyph;
    }
    CHECK(uses.size() == 15);
    CHECK(uses[Glyph::RING] == 4);
    for (const auto& [glyph, count] : uses)
        if (glyph != Glyph::RING) CHECK(count == 1);
    CHECK((by_slot[Equipslot::WEAPON] == Glyph::SWORD));
    CHECK((by_slot[Equipslot::CAP] == Glyph::CAP));
    CHECK((by_slot[Equipslot::RING4] == Glyph::RING));
    // The cash layer shows the same types.
    const EquipInventoryLayout cash({0, 400, 0, 240}, CELL, GAP, EquipInventoryLayout::CASH);
    for (size_t i = 0; i < cash.get_slots().size(); ++i)
        CHECK((cash.get_slots()[i].glyph == layout.get_slots()[i].glyph));
}

TEST_CASE("Empty equipped slots draw a faint glyph of their item type, never a text label, at every view")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(view_name());
        Panel panel(inventory);
        panel.render();
        for (const auto& slot : panel.get_equips().slots().get_slots())
        {
            CAPTURE(slot.equip_slot);
            const auto square = UIIcons::glyph_bounds(slot.bounds);
            REQUIRE(square.width() > 0);
            CHECK(inside(slot.bounds, square));
            // The worn top shows its item instead.
            CHECK(drew_glyph(slot.glyph, square, FAINT) == (slot.equip_slot != Equipslot::TOP));
        }
        for (const char* label : {"Cap", "Face", "Eye", "Ear", "Top", "Pants", "Shoes", "Glove", "Cape", "Weap", "Shld",
                 "Ring", "Pend", "Medal", "Belt"})
            CHECK_FALSE_MESSAGE(drawn(label), label);
    }

    // On the cash layer the worn cash cap hides the cap glyph and the top's slot is empty.
    viewport(1280, 720);
    Panel panel(inventory);
    REQUIRE(panel.tap(panel.layer_bounds(1)));
    panel.update();
    panel.render();
    const auto glyph_of = [&](Equipslot::Id id) {
        for (const auto& slot : panel.get_equips().slots().get_slots())
            if (slot.equip_slot == id) return UIIcons::glyph_bounds(slot.bounds);
        return Rectangle<int16_t>();
    };
    CHECK_FALSE(drew_glyph(UIIcons::Glyph::CAP, glyph_of(Equipslot::CAP), FAINT));
    CHECK(drew_glyph(UIIcons::Glyph::EQUIPMENT, glyph_of(Equipslot::TOP), FAINT));
    viewport(800, 600);
}

TEST_CASE("Inventory tabs are glyphs with their count inside the tab, and a press on one opens its tab, at every view")
{
    using UIIcons::Glyph;
    constexpr Glyph GLYPHS[] = {Glyph::SWORD, Glyph::POTION, Glyph::SIT, Glyph::BOX, Glyph::SKILLS};
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory);
    for (const auto& view : VIEWS)
    {
        viewport(view.width, view.height, view.touch);
        CAPTURE(view_name());
        Panel panel(inventory);
        panel.update();
        panel.render();
        for (const char* count : {"2", "3", "1", "0"})
            CHECK_MESSAGE(drawn(count), count);
        for (size_t tab = 0; tab < 5; ++tab)
        {
            CAPTURE(tab);
            const auto glyph = panel.tab_glyph(tab), area = panel.tab_area(tab);
            REQUIRE_FALSE(glyph.empty());
            CHECK(glyph.width() == glyph.height());
            CHECK(glyph.height() >= Constants::ui_pixels(16));
            CHECK(inside(area, glyph));
            // The glyph sits left of centre to leave the caption room on its right.
            CHECK(glyph.get_horizontal().center() <= area.get_horizontal().center());
            CHECK(drew_glyph(GLYPHS[tab], glyph, tab == EQUIP_TAB ? UIStyle::ORANGE : UIStyle::TEXT_MUTED));
        }
        CHECK(panel.tab_glyph(5).empty());

        // A press on a glyph, or on the tab's edge, opens that tab, which then draws in ORANGE.
        for (size_t tab : {ETC_TAB, USE_TAB})
        {
            CHECK(panel.tap(panel.tab_glyph(tab)));
            CHECK(panel.tab_index() == tab);
            panel.render();
            CHECK(drew_glyph(GLYPHS[tab], panel.tab_glyph(tab), UIStyle::ORANGE));
            CHECK(drew_glyph(GLYPHS[EQUIP_TAB], panel.tab_glyph(EQUIP_TAB), UIStyle::TEXT_MUTED));
        }
        const auto edge = panel.tab_area(CASH_TAB);
        CHECK(panel.tap(Point<int16_t>(static_cast<int16_t>(edge.r() - 2), static_cast<int16_t>(edge.t() + 2))));
        CHECK(panel.tab_index() == CASH_TAB);
    }

    // Desktop hover darkens a glyph; under the popup the tabs are hidden.
    viewport(640, 360);
    Panel panel(inventory);
    panel.update();
    panel.hover(Panel::middle(panel.tab_glyph(USE_TAB)));
    panel.render();
    CHECK(drew_glyph(Glyph::POTION, panel.tab_glyph(USE_TAB), UIStyle::TEXT));
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    panel.render();
    for (size_t tab = 0; tab < 5; ++tab)
        CHECK_FALSE(drew_glyph(GLYPHS[tab], panel.tab_glyph(tab), tab == EQUIP_TAB ? UIStyle::ORANGE : UIStyle::TEXT_MUTED));
    viewport(800, 600);
}

TEST_CASE("Close button and Escape close the bag and drop the drag")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    const auto base = cancelled_drags;

    panel.send_key(0, false, true);
    CHECK(panel.is_active());
    panel.send_key(0, true, true);
    CHECK_FALSE(panel.is_active());
    CHECK(cancelled_drags == base + 1);

    panel.toggle_active();
    REQUIRE(panel.is_active());
    CHECK(panel.close_area().width() >= Constants::ui_pixels(44));
    CHECK(panel.tap(panel.close_area()));
    CHECK_FALSE(panel.is_active());

    // With the popup open, the frame's Close under it is not reachable.
    panel.toggle_active();
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    panel.tap(panel.close_area());
    CHECK(panel.is_active());
    viewport(800, 600);
}

namespace
{
    constexpr int32_t PET_ITEM = 5000000, PET_ID = 9, SECOND_PET_ID = 11;

    // Two owned pets in CASH slots 1 and 2; the first is summoned as the lead pet.
    void own_pets(Inventory& inventory)
    {
        inventory.add_pet(InventoryType::CASH, 1, true, {PET_ITEM, -1, PET_ID, "Kitty", 7, 120, 80, {}});
        inventory.add_pet(InventoryType::CASH, 2, true, {PET_ITEM, -1, SECOND_PET_ID, "", 1, 0, 100, {}});
        pets::summoned() = {PET_ID, 0, 0};
    }
}

TEST_CASE("Pet items summon and dismiss from the Bag; other cash items do not")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    own_pets(inventory);
    inventory.add_item(InventoryType::CASH, 3, 5040000, true, -1, 1, "", 0);
    Panel panel(inventory);
    panel.show_tab(CASH_TAB);

    // The summoned pet offers Dismiss, the other one Summon; both send the toggle.
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    CHECK(panel.active(Panel::BT_ACTION));
    panel.render();
    CHECK(drawn("Dismiss"));
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK(commands == std::vector<std::string>{call("toggle_pet", 1, PET_ITEM)});

    commands.clear();
    panel.click(panel.center(2));
    panel.render();
    CHECK(drawn("Summon"));
    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK(commands == std::vector<std::string>{call("toggle_pet", 2, PET_ITEM)});

    commands.clear();
    panel.doubleclick(panel.center(1));
    CHECK(commands == std::vector<std::string>{call("toggle_pet", 1, PET_ITEM)});

    // A non-pet cash item has no action.
    commands.clear();
    panel.click(panel.center(3));
    CHECK_FALSE(panel.active(Panel::BT_ACTION));
    panel.doubleclick(panel.center(3));
    CHECK(commands.empty());
    pets::summoned() = {};
    viewport(800, 600);
}

TEST_CASE("The Pet layer shows the shown pet's ability slots, stats and buttons")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    own_pets(inventory);
    worn_pet_abilities.clear();
    Panel panel(inventory);

    // Outside the Pet layer its buttons stay hidden.
    CHECK_FALSE(panel.active(Panel::BT_PET_NEXT));
    CHECK_FALSE(panel.active(Panel::BT_PET_IGNORE));

    REQUIRE(panel.tap(panel.layer_bounds(2)));
    panel.update();
    CHECK(panel.get_equips().get_layer() == EquipInventoryLayout::PET);
    std::vector<int16_t> shown;
    for (const auto& slot : panel.get_equips().slots().get_slots())
        shown.push_back(slot.inventory_slot);
    CHECK(shown == std::vector<int16_t>{114, 121, 129, 122, 123, 124, 125, 126, 127, 128, 146});
    panel.render();
    CHECK(drawn("Kitty"));
    CHECK(drawn("Lv. 7"));
    CHECK(drawn("Closeness 120"));
    CHECK(drawn("Fullness 80"));
    // One pet out: no Next; no pendant: no Ignore.
    CHECK_FALSE(panel.active(Panel::BT_PET_NEXT));
    CHECK_FALSE(panel.active(Panel::BT_PET_IGNORE));

    worn_pet_abilities.insert({0, pets::Ability::IGNORE_PICKUP});
    panel.update();
    REQUIRE(panel.active(Panel::BT_PET_IGNORE));
    CHECK(panel.tap_button(Panel::BT_PET_IGNORE));
    CHECK(commands == std::vector<std::string>{call("open_pet_ignore", PET_ID)});

    // With a second pet out, Next shows it and its nine slots; its name falls back to the item name.
    pets::summoned() = {PET_ID, SECOND_PET_ID, 0};
    panel.update();
    REQUIRE(panel.active(Panel::BT_PET_NEXT));
    CHECK(panel.tap_button(Panel::BT_PET_NEXT));
    panel.update();
    CHECK(panel.shown_pet() == 1);
    CHECK(panel.get_equips().slots().get_slots().size() == 9);
    CHECK(panel.get_equips().slots().get_slots().front().inventory_slot == 130);
    CHECK_FALSE(panel.active(Panel::BT_PET_IGNORE));
    panel.render();
    CHECK(drawn("Lv. 1"));
    CHECK(panel.tap_button(Panel::BT_PET_NEXT));
    CHECK(panel.shown_pet() == 0);

    // Under a popup the Pet layer's buttons are out of reach; leaving the layer hides them.
    panel.show_tab(USE_TAB);
    panel.click(panel.center(1));
    REQUIRE(panel.popup_open());
    CHECK_FALSE(panel.active(Panel::BT_PET_NEXT));
    panel.tap_button(Panel::BT_CLOSE_ITEM);
    REQUIRE(panel.tap(panel.layer_bounds(0)));
    panel.update();
    CHECK_FALSE(panel.active(Panel::BT_PET_IGNORE));
    CHECK(panel.get_equips().get_layer() == EquipInventoryLayout::NORMAL);

    // No pet out.
    pets::summoned() = {};
    REQUIRE(panel.tap(panel.layer_bounds(2)));
    panel.update();
    panel.render();
    CHECK(drawn("No pet is out."));
    CHECK_FALSE(panel.active(Panel::BT_PET_IGNORE));
    CHECK_FALSE(panel.active(Panel::BT_PET_NEXT));
    worn_pet_abilities.clear();
    viewport(800, 600);
}

