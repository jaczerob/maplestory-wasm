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

#include "client/Constants.h"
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
        SETUP_ITEM = 3010000, TOP = 1040002, WEAPON = 1312004;
    constexpr int16_t STACK = 50;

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
        inventory.add_item(InventoryType::ETC, 1, ETC_ITEM, false, -1, 10, "", 0);
        inventory.set_meso(1234567);
    }

    class Panel : public UIItemInventory
    {
    public:
        using UIItemInventory::BT_GATHER;
        using UIItemInventory::BT_SORT;
        using UIItemInventory::columns;
        using UIItemInventory::content;
        using UIItemInventory::current_tab;
        using UIItemInventory::first_row;
        using UIItemInventory::select_tab;
        using UIItemInventory::selected_tab;
        using UIItemInventory::slot_at;
        using UIItemInventory::slot_bounds;
        using UIItemInventory::visible_rows;

        explicit Panel(const Inventory& inventory) : UIItemInventory(inventory)
        {
            update();
        }

        Point<int16_t> center(int16_t slot) const
        {
            const auto box = slot_bounds(slot);
            return {box.get_horizontal().center(), box.get_vertical().center()};
        }

        Rectangle<int16_t> tab_area(size_t tab) const { return chrome.at(tab + FIRST_TAB)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }
        Rectangle<int16_t> action_area(uint16_t id) const { return buttons.at(id)->bounds(position); }
        bool action_active(uint16_t id) const { return buttons.at(id)->is_active(); }
        int16_t pitch() const { return slot_bounds(2).l() - slot_bounds(1).l(); }

        // The scroll bar sits right of the grid; y selects a point along its visible span.
        Point<int16_t> bar(bool bottom) const
        {
            const int16_t gap = pitch() - slot_bounds(1).width();
            return {static_cast<int16_t>(content().r() - 4),
                static_cast<int16_t>(content().t() + (bottom ? static_cast<int>(visible_rows()) * pitch() - gap - 1 : 1))};
        }

        bool tap(Point<int16_t> at)
        {
            ++press_id;
            const bool handled = send_cursor(true, at).handled;
            send_cursor(false, at);
            return handled;
        }

        bool tap(const Rectangle<int16_t>& area)
        {
            return tap({area.get_horizontal().center(), area.get_vertical().center()});
        }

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

        void render()
        {
            draws.clear();
            rendered_text.clear();
            shapes.clear();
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
    Icon& grab(Panel& panel, int16_t slot)
    {
        dragged.clear();
        REQUIRE(panel.press(panel.center(slot)) == Cursor::GRABBING);
        REQUIRE(dragged.size() == 1);
        panel.release(panel.center(slot));
        return *dragged[0];
    }

    std::string tooltip(Panel& panel, int16_t slot)
    {
        panel.hover(panel.center(slot));
        return tooltips.empty() ? std::string() : tooltips.back();
    }
}

TEST_CASE("Inventory shows one tab per item type and each tab lists its own items")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    panel.render();
    for (const char* label : {"Inventory", "Equip", "Use", "Setup", "Etc", "Cash"})
        CHECK_MESSAGE(drawn(label), label);
    CHECK(panel.selected_tab() == EQUIP_TAB);
    CHECK(panel.current_tab() == InventoryType::EQUIP);
    // Equipment is inspected by slot, everything else by item.
    CHECK(tooltip(panel, 1) == "equip:1");

    struct Expected { size_t tab; InventoryType::Id type; std::string tip; };
    for (const auto& expected : {Expected{USE_TAB, InventoryType::USE, "item:" + std::to_string(RED_POTION)},
             Expected{SETUP_TAB, InventoryType::SETUP, "item:" + std::to_string(SETUP_ITEM)},
             Expected{ETC_TAB, InventoryType::ETC, "item:" + std::to_string(ETC_ITEM)}})
    {
        CAPTURE(expected.tab);
        CHECK(panel.tap(panel.tab_area(expected.tab)));
        CHECK(panel.selected_tab() == expected.tab);
        CHECK(panel.current_tab() == expected.type);
        CHECK(tooltip(panel, 1) == expected.tip);
    }

    CHECK(panel.tap(panel.tab_area(CASH_TAB)));
    CHECK(panel.current_tab() == InventoryType::CASH);
    // Empty cells show no tooltip.
    CHECK(tooltip(panel, 1) == "clear");

    // Out of range tabs are ignored, and tabs are full-size touch targets.
    panel.select_tab(5);
    CHECK(panel.selected_tab() == CASH_TAB);
    for (size_t tab = 0; tab < 5; ++tab)
    {
        CHECK(panel.tab_area(tab).height() >= Constants::ui_pixels(Constants::touch_first() ? 44 : 40));
        CHECK(panel.tab_area(tab).width() >= Constants::ui_pixels(44));
    }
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
    panel.select_tab(USE_TAB);
    panel.scroll_to_end();
    REQUIRE(panel.first_row() > 0);

    const auto cancels = cancelled_drags;
    tooltips.clear();
    panel.select_tab(ETC_TAB);
    CHECK(cancelled_drags == cancels + 1);
    CHECK(panel.first_row() == 0);
    CHECK(!tooltips.empty());
    CHECK(tooltips.back() == "clear");
    viewport(800, 600);
}

TEST_CASE("Grid columns follow the content width and cells stay tappable at compact and desktop sizes")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    stock(inventory, 48);
    size_t compact = 0, desktop = 0;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), size.x() == 568);
        Panel panel(inventory);
        panel.render();
        (size.x() == 568 ? compact : desktop) = panel.columns();

        const auto content = panel.content();
        REQUIRE(panel.columns() >= 1);
        REQUIRE(panel.visible_rows() >= 1);
        for (int16_t slot = 1; slot <= 48; ++slot)
        {
            const auto box = panel.slot_bounds(slot);
            if (box.empty()) continue;
            CHECK(box.width() >= 36);
            CHECK(box.height() >= 36);
            CHECK(content.contains(box.getlt()));
            CHECK(content.contains(box.getrb()));
            CHECK(panel.slot_at(panel.center(slot)) == slot);
        }
        // The first row holds exactly `columns` cells.
        CHECK(panel.slot_bounds(static_cast<int16_t>(panel.columns())).t() == panel.slot_bounds(1).t());
        CHECK(panel.slot_bounds(static_cast<int16_t>(panel.columns() + 1)).t() > panel.slot_bounds(1).t());
        CHECK(drawn("Gather"));
        CHECK(panel.action_area(Panel::BT_GATHER).height() >= Constants::ui_pixels(44));
        CHECK(content.contains(panel.action_area(Panel::BT_GATHER).getlt()));
        CHECK(content.contains(panel.action_area(Panel::BT_GATHER).getrb()));
        snapshot(artifact("inventory-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
    }
    CHECK(desktop > compact);
    viewport(800, 600);
}

TEST_CASE("Scrolling stays within the item rows and slots beyond the inventory are not selectable")
{
    Assets assets;
    reset_doubles();
    viewport(568, 320, true);
    Inventory inventory;
    stock(inventory, 96);
    inventory.add_item(InventoryType::USE, 96, RED_POTION, false, -1, 5, "", 0);
    Panel panel(inventory);
    panel.select_tab(USE_TAB);

    const size_t rows = (96 + panel.columns() - 1) / panel.columns();
    const size_t max_first = rows - panel.visible_rows();
    CHECK(panel.first_row() == 0);
    CHECK(panel.slot_bounds(96).empty());
    panel.send_scroll(1);
    CHECK(panel.first_row() == 0);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == 1);
    CHECK(panel.slot_bounds(1).empty());
    CHECK(panel.slot_at(panel.slot_bounds(1).getlt()) != 1);
    panel.scroll_to_end();
    CHECK(panel.first_row() == max_first);
    panel.send_scroll(-1);
    CHECK(panel.first_row() == max_first);
    CHECK_FALSE(panel.slot_bounds(96).empty());
    CHECK(tooltip(panel, 96) == "item:" + std::to_string(RED_POTION));
    CHECK(panel.slot_bounds(97).empty());
    panel.send_scroll(1);
    CHECK(panel.first_row() == max_first - 1);

    // The bar jumps to the pressed row and releasing outside the window ends the drag.
    ++press_id;
    CHECK(panel.send_cursor(true, panel.bar(false)).handled);
    CHECK(panel.first_row() == 0);
    CHECK(panel.send_cursor(true, panel.bar(true)).handled);
    CHECK(panel.first_row() == max_first);
    CHECK(panel.remove_cursor(true, panel.bar(false) + Point<int16_t>(0, -40)));
    CHECK(panel.first_row() == 0);
    CHECK_FALSE(panel.remove_cursor(false, {0, 0}));

    // A grid that fits has no bar to drag.
    Inventory small;
    stock(small, 8);
    Panel fitting(small);
    CHECK_FALSE(fitting.send_cursor(true, fitting.bar(true)).handled);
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
    panel.select_tab(USE_TAB);

    CHECK(panel.hover(panel.center(1)) == Cursor::CANGRAB);
    CHECK(tooltips == std::vector<std::string>{"item:" + std::to_string(RED_POTION)});
    CHECK(tooltip(panel, 2) == "item:" + std::to_string(SINGLE_POTION));
    CHECK(tooltip(panel, 4) == "clear");

    const auto first = panel.slot_bounds(1);
    panel.hover({static_cast<int16_t>(first.r() + 2), first.get_vertical().center()});
    CHECK(tooltips == std::vector<std::string>{"clear"});
    panel.hover({first.l(), static_cast<int16_t>(first.t() - 2)});
    CHECK(tooltips == std::vector<std::string>{"clear"});
    panel.hover({0, 0});
    CHECK(tooltips == std::vector<std::string>{"clear"});
    viewport(800, 600);
}

TEST_CASE("Mesos are shown with thousands separators and follow the inventory")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.render();
    CHECK(drawn("Mesos  1,234,567"));

    inventory.set_meso(0);
    panel.update();
    panel.render();
    CHECK(drawn("Mesos  0"));
    viewport(800, 600);
}

TEST_CASE("Double click uses potions, equips gear, and ignores scrolls, empty cells and gaps")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    // Equip tab: the equip request is validated by the player.
    panel.doubleclick(panel.center(1));
    REQUIRE(equips.size() == 1);
    CHECK(equips[0].first == 1);
    CHECK(equips[0].second == Equipslot::TOP);
    CHECK(packets.empty());

    panel.select_tab(USE_TAB);
    panel.doubleclick(panel.center(1));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 72);
    CHECK(short_at(packets[0], 6) == 1);

    // Scrolls are applied by dragging them onto equipment, not by double click.
    packets.clear();
    panel.doubleclick(panel.center(3));
    panel.doubleclick(panel.center(4));
    panel.doubleclick({0, 0});
    CHECK(packets.empty());

    panel.select_tab(ETC_TAB);
    panel.doubleclick(panel.center(1));
    CHECK(packets.empty());
    CHECK(equips.size() == 1);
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
    panel.select_tab(USE_TAB);

    CHECK(panel.press(panel.center(5)) != Cursor::GRABBING);
    CHECK(dragged.empty());

    const Icon& icon = grab(panel, 1);
    panel.send_icon(icon, panel.center(5));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 71);
    CHECK(move_of(packets[0]).type == InventoryType::USE);
    CHECK(move_of(packets[0]).slot == 1);
    CHECK(move_of(packets[0]).action == 5);

    // Same cell, the gap, and outside the grid do nothing.
    packets.clear();
    panel.send_icon(icon, panel.center(1));
    panel.send_icon(icon, {static_cast<int16_t>(panel.slot_bounds(1).r() + 2), panel.center(1).y()});
    panel.send_icon(icon, {0, 0});
    CHECK(packets.empty());

    // The icon cannot cross inventory types.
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

    panel.select_tab(USE_TAB);
    auto mapping = grab(panel, 1).get_key_mapping();
    CHECK(mapping.type == KeyType::ITEM);
    CHECK(mapping.action == RED_POTION);
    panel.select_tab(SETUP_TAB);
    mapping = grab(panel, 1).get_key_mapping();
    CHECK(mapping.type == KeyType::ITEM);
    CHECK(mapping.action == SETUP_ITEM);

    panel.select_tab(ETC_TAB);
    CHECK(grab(panel, 1).get_key_mapping().type == KeyType::NONE);
    panel.select_tab(EQUIP_TAB);
    CHECK(grab(panel, 1).get_key_mapping().type == KeyType::NONE);
    viewport(800, 600);
}

TEST_CASE("Dragging gear or scrolls onto the equipment panel equips or scrolls only matching slots")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    const Icon& gear = grab(panel, 1);
    gear.drop_on_equips(Equipslot::TOP);
    REQUIRE(equips.size() == 1);
    CHECK(equips[0] == std::make_pair<int16_t, Equipslot::Id>(1, Equipslot::TOP));
    // A top cannot go in the weapon slot, and ETC items cannot be equipped.
    gear.drop_on_equips(Equipslot::WEAPON);
    CHECK(equips.size() == 1);
    CHECK(packets.empty());

    panel.select_tab(USE_TAB);
    grab(panel, 3).drop_on_equips(Equipslot::TOP);
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 86);

    panel.select_tab(ETC_TAB);
    packets.clear();
    grab(panel, 1).drop_on_equips(Equipslot::TOP);
    CHECK(packets.empty());
    CHECK(equips.size() == 1);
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
    panel.select_tab(USE_TAB);
    const Icon& stack = grab(panel, 1);

    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    stack.drop_on_stage();
    auto prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    REQUIRE(focused_field);
    CHECK(packets.empty());

    // Cancel with Escape, with a zero, an oversized and a non-numeric count.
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
    CHECK(opcode(packets[0]) == 71);
    CHECK(move_of(packets[0]).type == InventoryType::USE);
    CHECK(move_of(packets[0]).slot == 1);
    CHECK(move_of(packets[0]).action == 0);
    CHECK(move_of(packets[0]).quantity == 7);

    // The default is one item and the largest valid count is the whole stack.
    packets.clear();
    stack.drop_on_stage();
    prompt = UI::get().get_element<UIEnterNumber>();
    REQUIRE(prompt);
    prompt->send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).quantity == 1);
    packets.clear();
    stack.drop_on_stage();
    prompt = UI::get().get_element<UIEnterNumber>();
    focused_field->change_text(std::to_string(STACK));
    prompt->send_key(KeyAction::RETURN, true, false);
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).quantity == STACK);
    viewport(800, 600);
}

TEST_CASE("Dropping a single item or equipment on the map needs no prompt")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);

    grab(panel, 1).drop_on_stage();
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).type == InventoryType::EQUIP);
    CHECK(move_of(packets[0]).action == 0);
    CHECK(move_of(packets[0]).quantity == 1);

    packets.clear();
    panel.select_tab(USE_TAB);
    grab(panel, 2).drop_on_stage();
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == 2);
    CHECK(move_of(packets[0]).quantity == 1);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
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
    panel.select_tab(USE_TAB);

    CHECK(panel.action_active(Panel::BT_GATHER));
    CHECK_FALSE(panel.action_active(Panel::BT_SORT));
    // The inactive button shares the spot but is inert.
    CHECK(panel.tap(panel.action_area(Panel::BT_GATHER)));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 69);
    CHECK(packets[0].at(6) == InventoryType::USE);

    panel.enable_sort();
    CHECK(panel.action_active(Panel::BT_SORT));
    CHECK_FALSE(panel.action_active(Panel::BT_GATHER));
    packets.clear();
    CHECK(panel.tap(panel.action_area(Panel::BT_SORT)));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 70);

    // Changing tab goes back to Gather.
    panel.select_tab(ETC_TAB);
    CHECK(panel.action_active(Panel::BT_GATHER));
    CHECK_FALSE(panel.action_active(Panel::BT_SORT));
    packets.clear();
    panel.tap(panel.action_area(Panel::BT_GATHER));
    REQUIRE(packets.size() == 1);
    CHECK(packets[0].at(6) == InventoryType::ETC);
    viewport(800, 600);
}

TEST_CASE("Inventory packets only mark the panel and icons load in update")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    stock(inventory);
    Panel panel(inventory);
    panel.select_tab(USE_TAB);

    inventory.add_item(InventoryType::USE, 5, SINGLE_POTION, false, -1, 1, "", 0);
    panel.modify(InventoryType::USE, 5, Inventory::ADD, 0);
    CHECK(tooltip(panel, 5) == "clear");
    const auto cancels = cancelled_drags;
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    CHECK(tooltip(panel, 5) == "item:" + std::to_string(SINGLE_POTION));

    // A change in another tab does not touch this one.
    inventory.add_item(InventoryType::ETC, 6, ETC_ITEM, false, -1, 1, "", 0);
    panel.modify(InventoryType::ETC, 6, Inventory::ADD, 0);
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    panel.select_tab(ETC_TAB);
    CHECK(tooltip(panel, 6) == "item:" + std::to_string(ETC_ITEM));

    // Invalid slots are ignored.
    const auto after_tab = cancelled_drags;
    panel.modify(InventoryType::ETC, 0, Inventory::ADD, 0);
    panel.modify(InventoryType::ETC, -3, Inventory::REMOVE, 0);
    panel.update();
    CHECK(cancelled_drags == after_tab);
    viewport(800, 600);
}

TEST_CASE("Close button and Escape close the inventory and drop the drag")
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
    viewport(800, 600);
}
