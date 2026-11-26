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
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;
    using namespace test_support;

    constexpr size_t EQUIP_TAB = 0, USE_TAB = 1, SETUP_TAB = 2, ETC_TAB = 3, CASH_TAB = 4;
    constexpr int32_t RED_POTION = 2000000, SINGLE_POTION = 2000001, SCROLL = 2040000, ETC_ITEM = 4000019,
        SETUP_ITEM = 3010000, TOP = 1040002, WEAPON = 1312004, CASH_CAP = 1002969, WORN_TOP = 1040003;
    constexpr int16_t STACK = 50, ETC_STACK = 10, CELL = 40, GAP = 4;
    constexpr uint16_t USE_ITEM = 72, MOVE_ITEM = 71, SCROLL_EQUIP = 86, GATHER = 69, SORT = 70;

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
        using UIItemInventory::BT_CASH;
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
        using UIItemInventory::first_row;
        using UIItemInventory::item_card;
        using UIItemInventory::popup_open;
        using UIItemInventory::scroll_area;
        using UIItemInventory::selection;
        using UIItemInventory::show_tab;
        using UIItemInventory::slot_at;
        using UIItemInventory::slot_bounds;
        using UIItemInventory::tab_index;
        using UIItemInventory::visible_rows;

        explicit Panel(const Inventory& inventory, const CharStats* stats = nullptr)
            : UIItemInventory(inventory, nullptr, stats)
        {
            update();
        }

        Point<int16_t> center(int16_t slot) const { return middle(slot_bounds(slot)); }

        Point<int16_t> worn(Equipslot::Id slot)
        {
            for (const auto& entry : get_equips().slots().get_slots())
                if (entry.equip_slot == slot)
                    return middle(entry.bounds);
            FAIL("missing slot");
            return {};
        }

        static Point<int16_t> middle(const Rectangle<int16_t>& area)
        {
            return {area.get_horizontal().center(), area.get_vertical().center()};
        }

        Rectangle<int16_t> tab_area(size_t tab) const { return buttons.at(BT_TAB + tab)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }
        Rectangle<int16_t> area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool active(uint16_t id) const { return buttons.at(id)->is_active(); }
        Button::State state(uint16_t id) const { return buttons.at(id)->get_state(); }
        int16_t pitch() const { return slot_bounds(2).l() - slot_bounds(1).l(); }
        // The right pane starts at 55% of the body.
        int16_t split() const { return static_cast<int16_t>(body().l() + body().width() * 55 / 100); }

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
            draw_checked(1.0f);
        }

        void scroll_to_end()
        {
            for (int i = 0; i < 200; ++i)
                send_scroll(-1);
        }
    };

    // MoveItem packet fields after the opcode and timestamp (short quantity).
    struct Move
    {
        int type;
        int16_t slot, action, quantity;
    };

    Move move_of(const std::vector<int8_t>& packet)
    {
        return {packet.at(6), short_at(packet, 7), short_at(packet, 9), short_at(packet, 11)};
    }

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
}

TEST_CASE("Bag shows its title, mesos, tabs with item counts, and each tab lists its own items")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    panel.render();
    for (const char* label : {"Bag", "Equip", "Use", "Setup", "Etc", "Cash", "Mesos 1,234,567", "2/24", "3", "0"})
        CHECK_MESSAGE(drawn(label), label);
    CHECK(panel.tab_index() == EQUIP_TAB);
    CHECK(panel.current_tab() == InventoryType::EQUIP);
    // Equipment is inspected by slot, everything else by item.
    CHECK(tooltip(panel, 1) == "equip:1");

    struct Expected { size_t tab; InventoryType::Id type; std::string tip; std::string used; };
    for (const auto& expected : {Expected{USE_TAB, InventoryType::USE, "item:" + std::to_string(RED_POTION), "3/24"},
             Expected{SETUP_TAB, InventoryType::SETUP, "item:" + std::to_string(SETUP_ITEM), "1/24"},
             Expected{ETC_TAB, InventoryType::ETC, "item:" + std::to_string(ETC_ITEM), "1/24"}})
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
        CHECK(panel.tab_area(tab).l() >= panel.split());
        CHECK(panel.tab_area(tab).height() >= Constants::ui_pixels(40));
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

    Panel anonymous(inventory);
    anonymous.render();
    CHECK_FALSE(drawn("berry"));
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

TEST_CASE("The grid has five columns in the right pane and scrolls within its rows at every size")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory, 96);
    inventory.add_item(InventoryType::USE, 96, RED_POTION, false, -1, 5, "", 0);
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        const bool touch = size.x() == 568;
        viewport(size.x(), size.y(), touch);
        Panel panel(inventory);
        panel.show_tab(USE_TAB);
        panel.render();

        const auto body = panel.body();
        CHECK(panel.columns() == 5);
        REQUIRE(panel.visible_rows() >= 1);
        for (int16_t slot = 1; slot <= 96; ++slot)
        {
            const auto box = panel.slot_bounds(slot);
            if (box.empty()) continue;
            CAPTURE(slot);
            CHECK(box.width() >= 36);
            CHECK(box.width() <= std::max<int>(36, Constants::ui_pixels(100)));
            CHECK(box.l() >= panel.split());
            CHECK(inside(body, box));
            CHECK(panel.slot_at(panel.center(slot)) == slot);
        }
        // Five cells per row, the sixth starts the next one.
        CHECK(panel.slot_bounds(5).t() == panel.slot_bounds(1).t());
        CHECK(panel.slot_bounds(6).t() > panel.slot_bounds(1).t());
        CHECK(panel.slot_bounds(6).l() == panel.slot_bounds(1).l());
        CHECK(panel.scroll_area().l() > panel.slot_bounds(5).r());
        CHECK(inside(body, panel.scroll_area()));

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

        // Gather and the used chip sit in the footer below the grid.
        const auto gather = panel.area(Panel::BT_GATHER);
        CHECK(gather.height() >= Constants::ui_pixels(44));
        CHECK(gather.l() >= panel.split());
        CHECK(inside(body, gather));
        snapshot(artifact("bag-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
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
    CHECK(packets.empty());

    // Worn items go back to the first free bag slot.
    panel.doubleclick(panel.worn(Equipslot::TOP));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == MOVE_ITEM);
    CHECK(move_of(packets[0]).slot == -Equipslot::TOP);
    CHECK(move_of(packets[0]).action == 3);

    packets.clear();
    panel.show_tab(USE_TAB);
    panel.doubleclick(panel.center(1));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == USE_ITEM);
    CHECK(short_at(packets[0], 6) == 1);

    // Scrolls are applied by dragging them onto equipment; empty cells and gaps do nothing.
    packets.clear();
    panel.doubleclick(panel.center(3));
    panel.doubleclick(panel.center(4));
    panel.doubleclick(panel.worn(Equipslot::PANTS));
    panel.doubleclick({0, 0});
    CHECK(packets.empty());

    panel.show_tab(ETC_TAB);
    panel.doubleclick(panel.center(1));
    CHECK(packets.empty());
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
    CHECK(packets.empty());
    CHECK(panel.popup_open());
    panel.doubleclick(panel.center(1));
    CHECK_FALSE(panel.popup_open());
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == USE_ITEM);

    // A double click elsewhere while another item's popup is open does nothing.
    packets.clear();
    panel.click(panel.center(2));
    panel.doubleclick(panel.center(1));
    CHECK(packets.empty());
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
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == MOVE_ITEM);
    CHECK(move_of(packets[0]).type == InventoryType::USE);
    CHECK(move_of(packets[0]).slot == 1);
    CHECK(move_of(packets[0]).action == 5);
    CHECK_FALSE(panel.popup_open());

    // The gap and outside the grid do nothing; another item's icon dropped on a slot does not open the popup.
    packets.clear();
    panel.send_icon(icon, {static_cast<int16_t>(panel.slot_bounds(1).r() + 2), panel.center(1).y()});
    panel.send_icon(icon, {0, 0});
    panel.send_icon(icon, panel.center(2));
    CHECK(packets.size() == 1);
    CHECK_FALSE(panel.popup_open());

    // The icon cannot cross inventory types.
    packets.clear();
    icon.drop_on_items(InventoryType::ETC, Equipslot::NONE, 5, false);
    CHECK(packets.empty());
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
    CHECK(packets.empty());

    panel.show_tab(USE_TAB);
    panel.send_icon(grab(panel, 3), panel.worn(Equipslot::TOP));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == SCROLL_EQUIP);

    panel.show_tab(ETC_TAB);
    packets.clear();
    panel.send_icon(grab(panel, 1), panel.worn(Equipslot::TOP));
    CHECK(packets.empty());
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
    CHECK(packets.empty());

    prompt->send_key(0, true, true);
    CHECK_FALSE(prompt->is_active());
    CHECK(packets.empty());

    stack.drop_on_stage();
    prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    for (const std::string count : std::vector<std::string>{"0", std::to_string(STACK + 1), "abc", "-3"})
    {
        CAPTURE(count);
        focused_field->change_text(count);
        prompt->send_key(KeyAction::RETURN, true, false);
        CHECK(packets.empty());
        CHECK(prompt->is_active());
    }

    focused_field->change_text("7");
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(prompt->is_active());
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == MOVE_ITEM);
    CHECK(move_of(packets[0]).type == InventoryType::USE);
    CHECK(move_of(packets[0]).slot == 1);
    CHECK(move_of(packets[0]).action == 0);
    CHECK(move_of(packets[0]).quantity == 7);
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
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).type == InventoryType::EQUIP);
    CHECK(move_of(packets[0]).action == 0);
    CHECK(move_of(packets[0]).quantity == 1);

    packets.clear();
    grab(panel, panel.worn(Equipslot::TOP)).drop_on_stage();
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == -Equipslot::TOP);
    CHECK(move_of(packets[0]).action == 0);

    packets.clear();
    panel.show_tab(USE_TAB);
    grab(panel, 2).drop_on_stage();
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == 2);
    CHECK(move_of(packets[0]).quantity == 1);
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
    for (uint16_t id : std::initializer_list<uint16_t>{Panel::BT_GATHER, Panel::BT_CASH, static_cast<uint16_t>(Panel::BT_TAB + USE_TAB)})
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
    for (const std::string text : {ItemData::get(RED_POTION).get_name(), std::to_string(STACK), std::string("Type: Use"),
             std::string("Use"), std::string("Drop")})
        CHECK_MESSAGE(drawn(text), text);

    // Hovering and wheel input under the popup do nothing.
    tooltips.clear();
    panel.send_cursor(false, panel.center(2));
    CHECK(std::find(tooltips.begin(), tooltips.end(), "item:" + std::to_string(SINGLE_POTION)) == tooltips.end());
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 0);

    CHECK(panel.tap_button(Panel::BT_ACTION));
    CHECK_FALSE(panel.popup_open());
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == USE_ITEM);
    CHECK(short_at(packets[0], 6) == 1);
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
    CHECK(packets.empty());
    auto prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    REQUIRE(focused_field);
    focused_field->change_text(std::to_string(ETC_STACK + 1));
    prompt->send_key(KeyAction::RETURN, true, false);
    CHECK(packets.empty());
    focused_field->change_text("4");
    prompt->send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).type == InventoryType::ETC);
    CHECK(move_of(packets[0]).action == 0);
    CHECK(move_of(packets[0]).quantity == 4);

    // A single potion drops without a prompt.
    packets.clear();
    prompt->deactivate();
    panel.show_tab(USE_TAB);
    panel.click(panel.center(2));
    CHECK(panel.tap_button(Panel::BT_DROP));
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == 2);
    CHECK(move_of(packets[0]).quantity == 1);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>()->is_active());
    viewport(800, 600);
}

TEST_CASE("Popup actions follow the item type: scrolls and setup items only drop")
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
    CHECK_FALSE(panel.active(Panel::BT_ACTION));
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
             std::string("Equipped"), std::string("Type: Top"), std::string("Equip")})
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
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == -Equipslot::TOP);
    CHECK(move_of(packets[0]).action == 3);

    // Drop unequips to the map.
    packets.clear();
    panel.click(panel.worn(Equipslot::TOP));
    CHECK(panel.tap_button(Panel::BT_DROP));
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).action == 0);

    // A full bag disables Unequip; pressing it keeps the popup and sends nothing.
    Inventory full;
    stock(full, 2);
    dress(full);
    Panel crowded(full);
    packets.clear();
    crowded.click(crowded.worn(Equipslot::TOP));
    CHECK(crowded.state(Panel::BT_ACTION) == Button::DISABLED);
    crowded.tap_button(Panel::BT_ACTION);
    CHECK(packets.empty());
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
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        const bool touch = size.x() == 568;
        viewport(size.x(), size.y(), touch);
        Panel panel(inventory);
        panel.click(panel.center(1));
        REQUIRE(panel.comparing());
        const auto bounds = Constants::usable_ui();
        CHECK(inside(bounds, panel.item_card().bounds()));
        CHECK(inside(bounds, panel.compare_card().bounds()));
        for (uint16_t id : {Panel::BT_DROP, Panel::BT_ACTION})
        {
            CHECK(inside(panel.item_card().bounds(), panel.area(id)));
            CHECK(panel.area(id).height() >= Constants::ui_pixels(touch ? 44 : 36));
        }
        CHECK(panel.area(Panel::BT_CLOSE_ITEM).height() >= Constants::ui_pixels(44) - 1);
        panel.render();
        snapshot(artifact("bag-popup-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
    }
    viewport(800, 600);
}

TEST_CASE("Gather and Sort buttons send their request for the current tab and only one is active")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.show_tab(USE_TAB);

    CHECK(panel.active(Panel::BT_GATHER));
    CHECK_FALSE(panel.active(Panel::BT_SORT));
    CHECK(panel.tap_button(Panel::BT_GATHER));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == GATHER);
    CHECK(packets[0].at(6) == InventoryType::USE);

    panel.enable_sort();
    CHECK(panel.active(Panel::BT_SORT));
    CHECK_FALSE(panel.active(Panel::BT_GATHER));
    packets.clear();
    CHECK(panel.tap_button(Panel::BT_SORT));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == SORT);

    // The popup hides Sort and closing it brings Sort back.
    panel.click(panel.center(1));
    CHECK_FALSE(panel.active(Panel::BT_SORT));
    panel.tap_button(Panel::BT_CLOSE_ITEM);
    CHECK(panel.active(Panel::BT_SORT));

    // Changing tab goes back to Gather.
    panel.show_tab(ETC_TAB);
    CHECK(panel.active(Panel::BT_GATHER));
    CHECK_FALSE(panel.active(Panel::BT_SORT));
    packets.clear();
    panel.tap_button(Panel::BT_GATHER);
    REQUIRE(packets.size() == 1);
    CHECK(packets[0].at(6) == InventoryType::ETC);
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
    CHECK(drawn("4/24"));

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
            const EquipInventoryLayout layout(area, CELL, GAP, cash);
            const auto& slots = layout.get_slots();
            REQUIRE(slots.size() == 18);

            std::set<int> equip, left_columns, right_columns;
            for (const auto& slot : slots)
            {
                CAPTURE(slot.label);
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
        }

    // Points between slots miss; too narrow an area has no preview.
    const EquipInventoryLayout layout({0, 400, 0, 220}, CELL, GAP, false);
    const auto& first = layout.get_slots().front();
    CHECK(layout.slot_at({static_cast<int16_t>(first.bounds.r() + GAP / 2), first.bounds.get_vertical().center()}) == nullptr);
    CHECK(layout.slot_at({-1, -1}) == nullptr);
    CHECK(EquipInventoryLayout({0, 200, 0, 220}, CELL, GAP, false).get_preview().empty());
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

TEST_CASE("Cash toggle swaps the equipped slots to the cash layer and back on the next update")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    Panel panel(inventory);
    CHECK_FALSE(panel.get_equips().showing_cash());

    const auto cancels = cancelled_drags;
    CHECK(panel.tap_button(Panel::BT_CASH));
    CHECK(panel.get_equips().showing_cash());
    panel.update();
    CHECK(cancelled_drags > cancels);
    CHECK(tooltip(panel, panel.worn(Equipslot::CAP)) == "equip:101");
    CHECK(tooltip(panel, panel.worn(Equipslot::TOP)) == "clear");
    CHECK(panel.get_equips().slots().get_slots().front().inventory_slot == 101);

    CHECK(panel.tap_button(Panel::BT_CASH));
    panel.update();
    CHECK_FALSE(panel.get_equips().showing_cash());
    CHECK(tooltip(panel, panel.worn(Equipslot::TOP)) == "equip:5");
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

TEST_CASE("Equipped slots, preview, and Cash stay inside the left pane at every size")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory);
    dress(inventory);
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), size.x() == 568);
        Panel panel(inventory);
        const auto& slots = panel.get_equips().slots();
        const auto body = panel.body();
        const auto left = Rectangle<int16_t>(body.l(), panel.split(), body.t(), body.b());
        CHECK_FALSE(slots.get_preview().empty());
        CHECK(inside(left, slots.get_preview()));
        // One compact block centred in the pane: the slot columns start at the preview's top and the preview is
        // two slot pitches wide.
        const auto& first = slots.get_slots().front().bounds;
        const auto& last = slots.get_slots()[9].bounds;
        const int pitch = slots.get_slots()[1].bounds.t() - first.t();
        CHECK(first.t() == slots.get_preview().t());
        CHECK(slots.get_preview().width() == 2 * pitch - (pitch - first.width()));
        CHECK(std::abs((first.l() - left.l()) - (left.r() - last.r())) <= 1);
        for (const auto& slot : slots.get_slots())
        {
            CHECK(slot.bounds.width() >= 36);
            // Icons are 32 UI pixels, so slots never shrink below 36 even where 80 CSS pixels are fewer.
            CHECK(slot.bounds.width() <= std::max<int>(36, Constants::ui_pixels(80)));
            CHECK(inside(left, slot.bounds));
        }
        const auto cash = panel.area(Panel::BT_CASH);
        CHECK(cash.height() >= Constants::ui_pixels(44));
        CHECK(inside(slots.get_preview(), cash));
    }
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
