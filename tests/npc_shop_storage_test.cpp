#include "support/assets.h"
#include "support/panel_doubles.h"
#include <doctest/doctest.h>

#include "client/Constants.h"
#include "client/Data/ItemData.h"
#include "client/IO/UI.h"
#include "client/IO/Components/PanelControls.h"
#include "client/IO/Components/PanelShell.h"
#include "client/IO/UITypes/UINotice.h"
#include "client/IO/UITypes/UIShop.h"
#include "client/IO/UITypes/UIStorage.h"
#include "client/Net/ShopStorage.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
    using namespace jrc;
    using namespace test_support;

    constexpr int32_t RED_POTION = 2000000, SINGLE_POTION = 2000001, STARS = 2070000, TOP = 1040002;
    constexpr int16_t STACK = 50;

    struct Assets
    {
        NxFile ui{"UI.nx", nl::nx::ui};
        NxFile character{"Character.nx", nl::nx::character};
        NxFile strings{"String.nx", nl::nx::string};
        NxFile item{"Item.nx", nl::nx::item};
    };

    void viewport(double width, double height, bool touch)
    {
        Constants::set_viewport_metrics(width, height, 1);
        Constants::set_usable_ui(0, 0, width, height, touch, false);
        reset_doubles();
        UI::get().remove_textfield();
    }

    void stock(Inventory& inventory)
    {
        for (auto type : {InventoryType::EQUIP, InventoryType::USE, InventoryType::SETUP, InventoryType::ETC,
                 InventoryType::CASH})
            inventory.set_slotmax(type, 24);
        inventory.add_item(InventoryType::EQUIP, 3, TOP, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::USE, 1, RED_POTION, false, -1, STACK, "", 0);
        inventory.add_item(InventoryType::USE, 2, SINGLE_POTION, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::USE, 5, STARS, false, -1, 100, "", 0);
        inventory.set_meso(1000);
    }

    Point<int16_t> center(const Rectangle<int16_t>& area)
    {
        return {area.get_horizontal().center(), area.get_vertical().center()};
    }

    void tap(UIElement& element, Point<int16_t> at)
    {
        ++press_id;
        element.send_cursor(true, at);
        element.send_cursor(false, at);
    }

    // Reads a window's protected buttons through a member pointer, without changing its type.
    struct Controls : UIElement
    {
        static Rectangle<int16_t> bounds(const UIElement& element, uint16_t id)
        {
            const auto buttons = &Controls::buttons;
            const auto position = &Controls::position;
            return (element.*buttons).at(id)->bounds(element.*position);
        }

        static const Button& button(const UIElement& element, uint16_t id)
        {
            const auto buttons = &Controls::buttons;
            return *(element.*buttons).at(id);
        }

        static void press(UIElement& element, uint16_t id)
        {
            tap(element, center(bounds(element, id)));
        }
    };

    // Another shell panel, to check that opening a shop or storage closes it.
    struct OtherPanel : UIPanel
    {
        OtherPanel() : UIPanel("Other") { update_screen(Constants::viewwidth(), Constants::viewheight()); }
        int closes = 0;

    protected:
        void close() override
        {
            ++closes;
            UIPanel::close();
        }
    };

    class Shop : public UIShop
    {
    public:
        using UIShop::BUY0;
        using UIShop::RECHARGE;
        using UIShop::SELL;
        using UIShop::TAB0;
        using UIShop::change_tab;
        using UIShop::merchant;
        using UIShop::owned;
        using UIShop::sell_tab;
        using UIShop::shop_panes;

        Shop(const CharLook& look, const Inventory& inventory) : UIShop(look, inventory) {}

        Rectangle<int16_t> action(uint16_t id) const { return buttons.at(id)->bounds(position); }
        const Button& control(uint16_t id) const { return *buttons.at(id); }
        void select_row(PanelList& list, size_t index) { tap(*this, center(list.row_bounds(index))); }
        void select_slot(size_t index) { tap(*this, center(owned.slot_bounds(index))); }
        void press(uint16_t id) { tap(*this, center(action(id))); }
    };

    class Storage : public UIStorage
    {
    public:
        using UIStorage::STORE;
        using UIStorage::STORE_MESOS;
        using UIStorage::SORT;
        using UIStorage::TAKE;
        using UIStorage::TAKE_MESOS;
        using UIStorage::bag;
        using UIStorage::current_tab;
        using UIStorage::select_tab;
        using UIStorage::storage_panes;
        using UIStorage::stored;

        explicit Storage(const Inventory& inventory) : UIStorage(inventory) {}

        Rectangle<int16_t> action(uint16_t id) const { return buttons.at(id)->bounds(position); }
        const Button& control(uint16_t id) const { return *buttons.at(id); }
        void select_slot(SlotGrid& grid, size_t index) { tap(*this, center(grid.slot_bounds(index))); }
        void press(uint16_t id) { tap(*this, center(action(id))); }
    };

    // The quantity dialog's stepper.
    class Quantity : public UIEnterNumber
    {
    public:
        using UIEnterNumber::UIEnterNumber;
        using UIEnterNumber::item_row;
        using UIEnterNumber::stepper;

        void press(Stepper::Control control) { tap(*this, center(stepper().control_bounds(control))); }
    };

    void check_inside(const Rectangle<int16_t>& outer, const Rectangle<int16_t>& inner)
    {
        CHECK(outer.contains(inner.getlt()));
        CHECK(outer.contains(inner.getrb()));
    }
}

namespace jrc::shop_storage
{
    using test_support::call;
    using test_support::commands;

    void buy(int16_t offer, int32_t item_id, int32_t quantity) { commands.push_back(call("buy", offer, item_id, quantity)); }
    void sell(int16_t slot, int32_t item_id, int32_t quantity) { commands.push_back(call("sell", slot, item_id, quantity)); }
    void recharge(int16_t slot) { commands.push_back(call("recharge", slot)); }
    void close_shop() { commands.push_back(call("close_shop")); }
    void withdraw(InventoryType::Id tab, uint8_t index) { commands.push_back(call("withdraw", tab, index)); }
    void deposit(int16_t slot, int32_t item_id, int32_t quantity) { commands.push_back(call("deposit", slot, item_id, quantity)); }
    void transfer_meso(int32_t amount) { commands.push_back(call("transfer_meso", amount)); }
    void arrange() { commands.push_back(call("arrange")); }
    void close_storage() { commands.push_back(call("close_storage")); }
}

TEST_CASE("Shop packets open and fill the shop without loading art until the next update")
{
    Assets assets;
    viewport(1280, 720, false);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    // The game builds the shop hidden at map entry; a panel opened later stays open until a shop opens.
    Shop shop(look, inventory);
    CHECK_FALSE(shop.is_active());
    OtherPanel other;
    CHECK(other.is_active());

    shop.reset(9010000);
    shop.add_item(RED_POTION, 50, 0, 0, 100);
    shop.add_rechargable(STARS, 500, 0, 0, 1, 800);
    CHECK(shop.is_active());
    CHECK_FALSE(other.is_active());
    CHECK(other.closes == 1);
    CHECK(shop.merchant.size() == 0);

    shop.update();
    REQUIRE(shop.merchant.size() == 2);
    CHECK(shop.owned.size() == 1);
    rendered_text.clear();
    shop.draw(1.0f);
    CHECK(drawn("Shop"));
    CHECK(drawn(ItemData::get(RED_POTION).get_name()));
    CHECK(drawn("50 mesos"));
    CHECK(drawn("1,000 mesos"));
    CHECK(drawn("Buy"));
    CHECK(commands.empty());
}

TEST_CASE("Shop panes pair merchant cards with Buy and the Bag grid at 568x320, 1280x720, and 1920x1080")
{
    Assets assets;
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        const bool touch = size.x() == 568;
        viewport(size.x(), size.y(), touch);
        Shop shop(look, inventory);
        shop.reset(0);
        for (int i = 0; i < 20; ++i)
            shop.add_item(RED_POTION, 50, 0, 0, 100);
        shop.update();
        const auto bounds = shop.get_bounds();
        const auto& panes = shop.shop_panes();
        const int16_t target = Constants::ui_pixels(44);
        CHECK(panes[0].r() <= panes[1].l());
        CHECK(panes[0].width() > panes[1].width());
        const auto merchant_row = shop.merchant.row_bounds(0);
        const auto owned_slot = shop.owned.slot_bounds(0);
        check_inside(panes[0], merchant_row);
        check_inside(panes[1], owned_slot);
        CHECK(owned_slot.width() == Constants::ui_pixels(52));
        CHECK(merchant_row.height() >= target);
        CHECK(shop.merchant.visible() >= 2);
        CHECK(shop.merchant.visible() < 20);

        // One Buy per visible card, inside it.
        for (uint16_t row = 0; row < shop.merchant.visible(); ++row)
        {
            CAPTURE(row);
            REQUIRE(shop.control(Shop::BUY0 + row).is_active());
            const auto buy = shop.action(Shop::BUY0 + row);
            CHECK(buy.height() >= target);
            check_inside(shop.merchant.row_bounds(row), buy);
        }
        for (uint16_t id : {static_cast<uint16_t>(Shop::SELL), static_cast<uint16_t>(Shop::TAB0)})
        {
            const auto area = shop.action(id);
            CHECK(area.height() >= (touch ? target : Constants::ui_pixels(36)));
            check_inside(panes[1], area);
            check_inside(bounds, area);
        }
        for (uint16_t tab = 1; tab < 5; ++tab)
        {
            CHECK(shop.action(Shop::TAB0 + tab).b() <= owned_slot.t());
            CHECK(shop.action(Shop::TAB0 + tab).l() >= shop.action(Shop::TAB0 + tab - 1).r());
        }
    }
}

TEST_CASE("Touch shop buys from a card's Buy and rejects out of range quantities")
{
    Assets assets;
    viewport(568, 320, true);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);
    shop.reset(0);
    shop.add_item(RED_POTION, 10, 0, 0, 5);
    shop.update();

    // Tapping a card twice only selects it on touch.
    shop.select_row(shop.merchant, 0);
    shop.select_row(shop.merchant, 0);
    CHECK(shop.merchant.selected() == 0);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    CHECK(commands.empty());

    shop.press(Shop::BUY0);
    auto dialog = UI::get().get_element<UIEnterNumber>();
    REQUIRE(dialog);
    REQUIRE(focused_field);
    for (const std::string value : {"6", "0", "abc", ""})
    {
        focused_field->change_text(value);
        dialog->send_key(KeyAction::RETURN, true, false);
        CHECK(dialog->is_active());
    }
    CHECK(commands.empty());
    dialog->send_key(0, true, true);
    CHECK_FALSE(dialog->is_active());
    CHECK(commands.empty());

    shop.press(Shop::BUY0);
    dialog = UI::get().get_element<UIEnterNumber>();
    REQUIRE(dialog);
    REQUIRE(focused_field);
    focused_field->change_text("5");
    dialog->send_key(KeyAction::RETURN, true, false);
    CHECK_FALSE(dialog->is_active());
    REQUIRE(commands.size() == 1);
    CHECK(commands.front() == call("buy", 0, RED_POTION, 5));
}

TEST_CASE("Shop single items confirm with Yes or No and buy exactly once")
{
    Assets assets;
    viewport(1280, 720, false);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);
    shop.reset(0);
    shop.add_item(RED_POTION, 10, 0, 0, 5);
    shop.add_item(TOP, 900, 0, 0, 1);
    shop.add_item(SINGLE_POTION, 900, 0, 0, 0);
    shop.update();

    // Unbuyable stock opens no prompt.
    shop.press(Shop::BUY0 + 2);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());

    shop.press(Shop::BUY0 + 1);
    auto confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    CHECK(shop.merchant.selected() == 1);
    Controls::press(*confirm, 1);
    CHECK_FALSE(confirm->is_active());
    CHECK(commands.empty());

    shop.press(Shop::BUY0 + 1);
    confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    Controls::press(*confirm, 0);
    CHECK_FALSE(confirm->is_active());
    REQUIRE(commands.size() == 1);
    CHECK(commands.front() == call("buy", 1, TOP, 1));
}

TEST_CASE("Desktop shop buys on a second click and sells on right click")
{
    Assets assets;
    viewport(1280, 720, false);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);
    shop.reset(0);
    shop.add_item(TOP, 900, 0, 0, 1);
    shop.update();

    shop.select_row(shop.merchant, 0);
    CHECK_FALSE(UI::get().get_element<UIYesNo>());
    shop.select_row(shop.merchant, 0);
    REQUIRE(UI::get().get_element<UIYesNo>());
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);

    // Right click on the Equip tab item sells it after a confirmation.
    commands.clear();
    shop.rightclick(center(shop.owned.slot_bounds(0)));
    auto confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    confirm->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands.front() == call("sell", 3, TOP, 1));

    // Hovering shows the stock tooltip and an equipment tooltip by inventory slot; empty grid space shows none.
    tooltips.clear();
    shop.send_cursor(false, center(shop.merchant.row_bounds(0)));
    shop.send_cursor(false, center(shop.owned.slot_bounds(0)));
    CHECK((tooltips == std::vector<std::string>{"item:" + std::to_string(TOP), "equip:3"}));
}

TEST_CASE("Shop sells stacks by quantity, single items by confirmation, and switches tabs")
{
    Assets assets;
    viewport(568, 320, true);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);
    shop.reset(0);
    shop.update();
    CHECK(shop.sell_tab() == InventoryType::EQUIP);
    CHECK(shop.owned.size() == 1);

    shop.press(Shop::TAB0 + 1);
    shop.update();
    CHECK(shop.sell_tab() == InventoryType::USE);
    REQUIRE(shop.owned.size() == 3);
    CHECK(shop.control(Shop::SELL).get_state() == Button::DISABLED);
    shop.press(Shop::SELL);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());

    shop.select_slot(0);
    shop.press(Shop::SELL);
    auto amount = UI::get().get_element<UIEnterNumber>();
    REQUIRE(amount);
    REQUIRE(focused_field);
    focused_field->change_text(std::to_string(STACK + 1));
    amount->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.empty());
    focused_field->change_text("20");
    amount->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 1);
    CHECK(commands.back() == call("sell", 1, RED_POTION, 20));

    shop.select_slot(1);
    shop.press(Shop::SELL);
    auto confirm = UI::get().get_element<UIYesNo>();
    REQUIRE(confirm);
    confirm->send_key(0, true, true);
    CHECK(commands.size() == 1);
    shop.press(Shop::SELL);
    UI::get().get_element<UIYesNo>()->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 2);
    CHECK(commands.back() == call("sell", 2, SINGLE_POTION, 1));

    // An inventory change on the shown tab refreshes the grid and clears the selection.
    inventory.modify(InventoryType::USE, 2, Inventory::REMOVE, 0, Inventory::MOVE_INTERNAL);
    shop.modify(InventoryType::USE);
    shop.update();
    CHECK(shop.owned.size() == 2);
    CHECK(shop.owned.selected() == -1);
}

TEST_CASE("Recharge appears only for stars and bullets on the Use tab and sends one request")
{
    Assets assets;
    viewport(1280, 720, false);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);
    shop.reset(0);
    shop.update();
    CHECK_FALSE(shop.control(Shop::RECHARGE).is_active());

    shop.press(Shop::TAB0 + 1);
    shop.update();
    shop.select_slot(0);
    CHECK_FALSE(shop.control(Shop::RECHARGE).is_active());
    shop.select_slot(2);
    REQUIRE(shop.control(Shop::RECHARGE).is_active());
    CHECK_FALSE(shop.action(Shop::RECHARGE).overlaps(shop.action(Shop::SELL)));
    shop.press(Shop::RECHARGE);
    REQUIRE(commands.size() == 1);
    CHECK(commands.front() == call("recharge", 5));
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
}

TEST_CASE("Shop leaves once through the close button, Escape, or another panel opening")
{
    Assets assets;
    viewport(1280, 720, false);
    const CharLook look;
    Inventory inventory;
    stock(inventory);
    Shop shop(look, inventory);

    shop.reset(0);
    shop.update();
    shop.send_key(0, true, true);
    CHECK_FALSE(shop.is_active());
    REQUIRE(commands.size() == 1);
    CHECK(commands.back() == call("close_shop"));
    shop.send_key(0, true, true);
    CHECK(commands.size() == 1);

    shop.reset(0);
    const auto bounds = jrc::PanelFrame::compute(jrc::Constants::usable_ui(), jrc::Constants::ui_per_css(), false, false, jrc::Constants::touch_first()).card;
    tap(shop, {static_cast<int16_t>(bounds.r() - Constants::ui_pixels(24)),
        static_cast<int16_t>(bounds.t() + Constants::ui_pixels(24))});
    CHECK_FALSE(shop.is_active());
    REQUIRE(commands.size() == 2);
    CHECK(commands.back() == call("close_shop"));

    shop.reset(0);
    OtherPanel other;
    CHECK_FALSE(shop.is_active());
    REQUIRE(commands.size() == 3);
    CHECK(commands.back() == call("close_shop"));
}

TEST_CASE("Storage takes and stores the selected item and moves mesos within limits")
{
    Assets assets;
    viewport(568, 320, true);
    Inventory inventory;
    stock(inventory);
    Storage storage(inventory);
    CHECK_FALSE(storage.is_active());
    OtherPanel other;
    storage.open(9030000, 4, 0);
    CHECK(storage.is_active());
    CHECK(other.closes == 1);
    EnumMap<InventoryType::Id, std::vector<UIStorage::ItemEntry>> items;
    items[InventoryType::EQUIP] = {{TOP, 1}, {TOP, 1}};
    items[InventoryType::USE] = {{RED_POTION, 30}};
    storage.set_items_for_all(items);
    storage.update();
    REQUIRE(storage.stored.size() == 2);
    REQUIRE(storage.bag.grid().size() == 1);

    // Retrieve and Store need a selection; empty storage mesos disable Withdraw.
    for (uint16_t id : {Storage::TAKE, Storage::STORE, Storage::TAKE_MESOS})
    {
        CHECK(storage.control(id).get_state() == Button::DISABLED);
        storage.press(id);
    }
    CHECK(commands.empty());
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());

    storage.select_slot(storage.stored, 0);
    storage.press(Storage::TAKE);
    storage.press(Storage::TAKE);
    REQUIRE(commands.size() == 1);
    CHECK(commands.back() == call("withdraw", InventoryType::EQUIP, 0));

    storage.select_slot(storage.bag.grid(), 0);
    CHECK(storage.stored.selected() == -1);
    storage.press(Storage::STORE);
    REQUIRE(commands.size() == 2);
    CHECK(commands.back() == call("deposit", 3, TOP, 1));

    // Stacks ask for a quantity.
    storage.select_tab(1);
    storage.update();
    CHECK(storage.current_tab() == InventoryType::USE);
    CHECK(storage.stored.size() == 1);
    REQUIRE(storage.bag.grid().size() == 3);
    storage.select_slot(storage.bag.grid(), 0);
    storage.press(Storage::STORE);
    auto amount = UI::get().get_element<UIEnterNumber>();
    REQUIRE(amount);
    REQUIRE(focused_field);
    focused_field->change_text(std::to_string(STACK + 1));
    amount->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.size() == 2);
    focused_field->change_text("7");
    amount->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 3);
    CHECK(commands.back() == call("deposit", 1, RED_POTION, 7));

    // Mesos: deposit up to the carried amount, sent as a negative change.
    storage.press(Storage::STORE_MESOS);
    amount = UI::get().get_element<UIEnterNumber>();
    REQUIRE(amount);
    focused_field->change_text("1001");
    amount->send_key(KeyAction::RETURN, true, false);
    CHECK(commands.size() == 3);
    focused_field->change_text("400");
    amount->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 4);
    CHECK(commands.back() == call("transfer_meso", -400));

    storage.set_meso(250);
    storage.update();
    storage.press(Storage::TAKE_MESOS);
    amount = UI::get().get_element<UIEnterNumber>();
    REQUIRE(amount);
    focused_field->change_text("250");
    amount->send_key(KeyAction::RETURN, true, false);
    REQUIRE(commands.size() == 5);
    CHECK(commands.back() == call("transfer_meso", 250));

    storage.press(Storage::SORT);
    REQUIRE(commands.size() == 6);
    CHECK(commands.back() == call("arrange"));
}

TEST_CASE("Storage without carried mesos offers no deposit and shows its slot use and mesos")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    stock(inventory);
    inventory.set_meso(0);
    Storage storage(inventory);
    storage.open(0, 2, 5);
    storage.set_items_for_tab(InventoryType::EQUIP, {{TOP, 1}, {TOP, 1}});
    storage.update();
    CHECK(storage.control(Storage::STORE_MESOS).get_state() == Button::DISABLED);
    storage.press(Storage::STORE_MESOS);
    CHECK_FALSE(UI::get().get_element<UIEnterNumber>());
    rendered_text.clear();
    storage.draw(1.0f);
    CHECK(drawn("2 / 2"));
    CHECK(drawn("5 mesos"));
    CHECK(drawn("0 mesos"));
    CHECK(drawn("Storage"));
    CHECK(drawn("Bag"));

    // Full storage is the server's to reject: Store still sends one request.
    storage.select_slot(storage.bag.grid(), 0);
    storage.press(Storage::STORE);
    REQUIRE(commands.size() == 1);
    CHECK(commands.back() == call("deposit", 3, TOP, 1));

    // Desktop: a second click takes the item, right click stores.
    storage.select_slot(storage.stored, 0);
    storage.select_slot(storage.stored, 0);
    REQUIRE(commands.size() == 2);
    CHECK(commands.back() == call("withdraw", InventoryType::EQUIP, 0));
    storage.rightclick(center(storage.bag.grid().slot_bounds(0)));
    REQUIRE(commands.size() == 3);
    CHECK(commands.back() == call("deposit", 3, TOP, 1));
}

TEST_CASE("Storage panes, scrolling, and selection fit 568x320, 1280x720, and 1920x1080")
{
    Assets assets;
    Inventory inventory;
    stock(inventory);
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), true);
        Storage storage(inventory);
        storage.open(0, 250, 0);
        storage.set_items_for_tab(InventoryType::EQUIP, std::vector<UIStorage::ItemEntry>(250, {TOP, 1}));
        storage.update();
        const auto bounds = storage.get_bounds();
        const auto& panes = storage.storage_panes();
        const int16_t target = Constants::ui_pixels(44);
        CHECK(panes[0].r() <= panes[1].l());
        for (uint16_t id : {Storage::TAKE, Storage::SORT, Storage::TAKE_MESOS})
            check_inside(panes[0], storage.action(id));
        for (uint16_t id : {Storage::STORE, Storage::STORE_MESOS})
            check_inside(panes[1], storage.action(id));
        for (uint16_t id : {Storage::TAKE, Storage::SORT, Storage::TAKE_MESOS, Storage::STORE, Storage::STORE_MESOS})
        {
            CHECK(storage.action(id).height() >= target);
            check_inside(bounds, storage.action(id));
        }
        check_inside(panes[0], storage.stored.slot_bounds(0));
        check_inside(panes[1], storage.bag.grid().slot_bounds(0));
        CHECK_FALSE(storage.stored.slot_bounds(0).overlaps(storage.action(Storage::TAKE_MESOS)));
        CHECK_FALSE(storage.stored.slot_bounds(0).overlaps(storage.action(Storage::TAKE)));

        // A row scrolls by the wheel; the selection stays.
        storage.select_slot(storage.stored, 0);
        storage.send_cursor(false, center(storage.stored.slot_bounds(0)));
        storage.send_scroll(-1);
        CHECK(storage.stored.first_row() == 1);
        CHECK(storage.stored.selected() == 0);
        CHECK(storage.stored.slot_bounds(0).empty());
        storage.press(Storage::TAKE);
        REQUIRE(commands.size() == 1);
        CHECK(commands.back() == call("withdraw", InventoryType::EQUIP, 0));
        // Touch clears the selection after a request.
        CHECK(storage.stored.selected() == -1);
    }
}

TEST_CASE("Storage leaves once through Escape or the close button")
{
    Assets assets;
    viewport(1280, 720, false);
    Inventory inventory;
    stock(inventory);
    Storage storage(inventory);
    storage.open(0, 4, 0);
    storage.update();
    storage.send_key(0, true, true);
    CHECK_FALSE(storage.is_active());
    REQUIRE(commands.size() == 1);
    CHECK(commands.back() == call("close_storage"));

    storage.open(0, 4, 0);
    const auto bounds = jrc::PanelFrame::compute(jrc::Constants::usable_ui(), jrc::Constants::ui_per_css(), false, false, jrc::Constants::touch_first()).card;
    tap(storage, {static_cast<int16_t>(bounds.r() - Constants::ui_pixels(24)),
        static_cast<int16_t>(bounds.t() + Constants::ui_pixels(24))});
    CHECK_FALSE(storage.is_active());
    REQUIRE(commands.size() == 2);
    CHECK(commands.back() == call("close_storage"));
}

TEST_CASE("Yes/No and OK notices call back exactly once per choice")
{
    Assets assets;
    viewport(1280, 720, false);
    std::vector<bool> answers;
    UIYesNo yes_click("Proceed?", [&](bool yes) { answers.push_back(yes); });
    // A second event in the same press must not answer again.
    ++press_id;
    const auto yes_center = center(Controls::bounds(yes_click, 0));
    yes_click.send_cursor(true, yes_center);
    yes_click.send_cursor(true, yes_center);
    yes_click.send_cursor(false, yes_center);
    UIYesNo no_click("Proceed?", [&](bool yes) { answers.push_back(yes); });
    Controls::press(no_click, 1);
    UIYesNo enter("Proceed?", [&](bool yes) { answers.push_back(yes); });
    enter.send_key(KeyAction::RETURN, false, false);
    enter.send_key(KeyAction::RETURN, true, false);
    UIYesNo escape("Proceed?", [&](bool yes) { answers.push_back(yes); });
    escape.send_key(0, true, true);
    UIYesNo other_key("Proceed?", [&](bool yes) { answers.push_back(yes); });
    other_key.send_key(KeyAction::UP, true, false);
    CHECK(other_key.is_active());
    // The header Close declines.
    UIYesNo closed("Proceed?", [&](bool yes) { answers.push_back(yes); });
    Controls::press(closed, 100);
    CHECK((answers == std::vector<bool>{true, false, true, false, false}));
    CHECK_FALSE(yes_click.is_active());
    CHECK_FALSE(no_click.is_active());
    CHECK_FALSE(closed.is_active());

    int oks = 0;
    UIOk button("Done.", [&] { ++oks; });
    Controls::press(button, 0);
    UIOk key("Done.", [&] { ++oks; });
    key.send_key(KeyAction::RETURN, true, false);
    UIOk escaped("Done.", [&] { ++oks; });
    escaped.send_key(0, true, true);
    UIOk close("Done.", [&] { ++oks; });
    Controls::press(close, 100);
    CHECK(oks == 4);
    CHECK_FALSE(button.is_active());

    // Invites answer with Accept (primary, right) and Decline (secondary, left).
    UIYesNo invite("Robin invited you to a party.", [&](bool yes) { answers.push_back(yes); }, "Accept", "Decline",
        "Party Invite");
    rendered_text.clear();
    invite.draw(1.0f);
    CHECK(drawn("Accept"));
    CHECK(drawn("Decline"));
    CHECK(drawn("Party Invite"));
    CHECK(Controls::bounds(invite, 1).r() < Controls::bounds(invite, 0).l());
    Controls::press(invite, 0);
    CHECK(answers.back());
}

TEST_CASE("Number notice accepts values within bounds and cancels without calling back")
{
    Assets assets;
    viewport(568, 320, true);
    std::vector<int32_t> values;
    UIEnterNumber cancel("How many?", [&](int32_t value) { values.push_back(value); }, 1, 10, 3);
    REQUIRE(focused_field);
    CHECK(focused_field->get_text() == "3");
    Controls::press(cancel, 1);
    CHECK_FALSE(cancel.is_active());
    CHECK(focused_field == nullptr);

    UIEnterNumber invalid_ok("How many?", [&](int32_t value) { values.push_back(value); }, 1, 10, 3);
    for (const std::string value : {"11", "0", "2x", ""})
    {
        focused_field->change_text(value);
        Controls::press(invalid_ok, 0);
        CHECK(invalid_ok.is_active());
    }
    invalid_ok.send_key(0, true, true);
    CHECK_FALSE(invalid_ok.is_active());

    UIEnterNumber closed("How many?", [&](int32_t value) { values.push_back(value); }, 1, 10, 3);
    Controls::press(closed, 100);
    CHECK_FALSE(closed.is_active());

    UIEnterNumber accept("How many?", [&](int32_t value) { values.push_back(value); }, -5, 10, 0);
    CHECK(focused_field->get_browser_input() == Textfield::BrowserInput::Text);
    focused_field->change_text("-5");
    Controls::press(accept, 0);
    CHECK_FALSE(accept.is_active());
    CHECK((values == std::vector<int32_t>{-5}));
}

TEST_CASE("Quantity stepper stays within its range, Max fills it, and Cancel sends nothing")
{
    Assets assets;
    viewport(1280, 720, false);
    std::vector<int32_t> values;
    Quantity quantity("How many would you like to sell?", [&](int32_t value) { values.push_back(value); }, 1, 25, 1,
        RED_POTION, "Sell");
    REQUIRE(focused_field);
    CHECK(quantity.stepper().value() == 1);

    quantity.press(Stepper::MINUS);
    quantity.press(Stepper::MINUS_TEN);
    CHECK(quantity.stepper().value() == 1);
    CHECK(focused_field->get_text() == "1");
    quantity.press(Stepper::PLUS);
    quantity.press(Stepper::PLUS_TEN);
    CHECK(quantity.stepper().value() == 12);
    CHECK(focused_field->get_text() == "12");
    quantity.press(Stepper::PLUS_TEN);
    quantity.press(Stepper::PLUS_TEN);
    CHECK(quantity.stepper().value() == 25);
    quantity.press(Stepper::MINUS_TEN);
    CHECK(focused_field->get_text() == "15");
    quantity.press(Stepper::MAX);
    CHECK(focused_field->get_text() == "25");

    // A typed value is the base for the next step.
    focused_field->change_text("7");
    quantity.press(Stepper::PLUS);
    CHECK(focused_field->get_text() == "8");
    CHECK(values.empty());

    // The item shows above the stepper; the primary action is labelled and sends the value once.
    quantity.update();
    rendered_text.clear();
    quantity.draw(1.0f);
    CHECK(drawn(ItemData::get(RED_POTION).get_name()));
    CHECK(drawn("Sell"));
    CHECK(drawn("Cancel"));
    CHECK(quantity.item_row().b() <= quantity.stepper().control_bounds(Stepper::MINUS).t());
    Controls::press(quantity, 0);
    CHECK((values == std::vector<int32_t>{8}));
    CHECK_FALSE(quantity.is_active());

    Quantity cancelled("How many?", [&](int32_t value) { values.push_back(value); }, 1, 25, 1, RED_POTION, "Drop");
    cancelled.press(Stepper::MAX);
    Controls::press(cancelled, 1);
    CHECK_FALSE(cancelled.is_active());
    CHECK(values.size() == 1);
}

TEST_CASE("Dialogs are centred cards over a backdrop with 44 px touch buttons at 568x320, 1280x720, and 1920x1080")
{
    Assets assets;
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720), Point<int16_t>(1920, 1080)})
    {
        CAPTURE(size.x());
        const bool touch = size.x() == 568;
        viewport(size.x(), size.y(), touch);
        UIYesNo question("A fairly long question that needs to wrap onto more than one line here?", [](bool) {});
        Quantity number("How many?", [](int32_t) {}, 1, 5, 1, RED_POTION, "Drop");
        UIOk notice("Done.", [] {});
        const auto usable = Constants::usable_ui();
        for (const UIElement* dialog : {static_cast<const UIElement*>(&question), static_cast<const UIElement*>(&number),
                 static_cast<const UIElement*>(&notice)})
        {
            const auto bounds = static_cast<const UIWindow*>(dialog)->get_bounds();
            CHECK(bounds.width() <= std::min<int>(usable.width() * 8 / 10, Constants::ui_pixels(720)));
            check_inside(usable, bounds);
            CHECK(std::abs((bounds.l() + bounds.r()) - (usable.l() + usable.r())) <= 1);
            CHECK(std::abs((bounds.t() + bounds.b()) - (usable.t() + usable.b())) <= 1);
            const auto primary = Controls::bounds(*dialog, 0);
            CHECK(primary.height() >= Constants::ui_pixels(touch ? 44 : 34));
            CHECK(primary.width() >= Constants::ui_pixels(96));
            check_inside(bounds, primary);
            check_inside(bounds, Controls::bounds(*dialog, 100));
            if (dialog == &notice) continue;
            const auto secondary = Controls::bounds(*dialog, 1);
            CHECK(secondary.r() < primary.l());
            check_inside(bounds, secondary);
        }
        for (int control = 0; control < Stepper::NUM_CONTROLS; ++control)
        {
            const auto area = number.stepper().control_bounds(static_cast<Stepper::Control>(control));
            CHECK(area.height() >= Constants::ui_pixels(touch ? 44 : 36));
            check_inside(number.get_bounds(), area);
        }

        // The backdrop covers the canvas behind the card.
        shapes.clear();
        question.draw(1.0f);
        CHECK(std::find(shapes.begin(), shapes.end(), Constants::screen_ui()) != shapes.end());

        // The whole value field focuses the number field.
        Controls::press(number, 1);
        Quantity again("How many?", [](int32_t) {}, 1, 5, 1);
        const auto field = focused_field;
        REQUIRE(field);
        field->set_state(Textfield::NORMAL);
        tap(again, {static_cast<int16_t>(again.stepper().value_bounds().l() + 2),
            again.stepper().value_bounds().get_vertical().center()});
        CHECK(field->get_state() == Textfield::FOCUSED);
    }
}
