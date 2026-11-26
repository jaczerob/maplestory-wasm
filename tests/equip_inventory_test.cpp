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
#include "client/IO/Components/EquipInventoryLayout.h"
#include "client/IO/UI.h"
#include "client/IO/UITypes/UIEquipInventory.h"
#include "nlnx/nx.hpp"

namespace
{
    using namespace jrc;
    using namespace test_support;

    constexpr int16_t CELL = 40, GAP = 4;
    constexpr int32_t TOP = 1040002, WEAPON = 1312004, CASH_CAP = 1002969, SPARE_TOP = 1040003;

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

    // Worn: a top and a weapon, plus a cash cap. One spare equip sits in the bag.
    void dress(Inventory& inventory, uint8_t bag_slots = 24)
    {
        inventory.set_slotmax(InventoryType::EQUIP, bag_slots);
        inventory.add_item(InventoryType::EQUIPPED, Equipslot::TOP, TOP, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::EQUIPPED, Equipslot::WEAPON, WEAPON, false, -1, 1, "", 0);
        inventory.add_item(InventoryType::EQUIPPED, 100 + Equipslot::CAP, CASH_CAP, true, -1, 1, "", 0);
        inventory.add_item(InventoryType::EQUIP, 1, SPARE_TOP, false, -1, 1, "", 0);
    }

    class Panel : public UIEquipInventory
    {
    public:
        using UIEquipInventory::BT_CASH;
        using UIEquipInventory::content;
        using UIEquipInventory::selected_tab;
        using UIEquipInventory::showing_cash;
        using UIEquipInventory::slots;

        explicit Panel(const Inventory& inventory) : UIEquipInventory(inventory)
        {
            update();
        }

        Point<int16_t> center(Equipslot::Id slot) const
        {
            for (const auto& entry : slots().get_slots())
                if (entry.equip_slot == slot)
                    return {entry.bounds.get_horizontal().center(), entry.bounds.get_vertical().center()};
            FAIL("missing slot");
            return {};
        }

        Rectangle<int16_t> tab_area(size_t tab) const { return chrome.at(tab + FIRST_TAB)->bounds(position); }
        Rectangle<int16_t> close_area() const { return chrome.front()->bounds(position); }
        Rectangle<int16_t> cash_area() const { return buttons.at(BT_CASH)->bounds(position); }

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
            draw_checked(1.0f);
        }
    };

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

    // MoveItem packet fields after the opcode and timestamp.
    struct Move
    {
        int type;
        int16_t slot, action, quantity;
    };

    Move move_of(const std::vector<int8_t>& packet)
    {
        return {packet.at(6), short_at(packet, 7), short_at(packet, 9), short_at(packet, 11)};
    }
}

TEST_CASE("Equipment layout places 18 unique slots around a preview without overlap")
{
    const Rectangle<int16_t> areas[] = {{10, 534, 100, 240}, {10, 634, 100, 640}, {10, 400, 100, 400}};
    for (bool cash : {false, true})
        for (const auto& area : areas)
        {
            CAPTURE(area.height());
            const EquipInventoryLayout layout(area, CELL, GAP, cash);
            const auto& slots = layout.get_slots();
            REQUIRE(slots.size() == 18);

            std::set<int> equip;
            for (const auto& slot : slots)
            {
                CAPTURE(slot.label);
                CHECK(equip.insert(slot.equip_slot).second);
                CHECK(slot.equip_slot != Equipslot::NONE);
                CHECK(slot.inventory_slot == slot.equip_slot + (cash ? 100 : 0));
                CHECK(slot.bounds.width() == CELL);
                CHECK(slot.bounds.height() == CELL);
                CHECK(area.contains(slot.bounds.getlt()));
                CHECK(area.contains(slot.bounds.getrb()));
                // A 32 px item icon fits the slot.
                CHECK(slot.bounds.contains(slot.icon_position()));
                CHECK(slot.bounds.contains(slot.icon_position() + Point<int16_t>(32, 32)));
                CHECK(layout.slot_at({slot.bounds.get_horizontal().center(), slot.bounds.get_vertical().center()}) == &slot);
                for (const auto& other : slots)
                    if (&other != &slot)
                        CHECK_FALSE(slot.bounds.overlaps(other.bounds));
                if (!layout.get_preview().empty())
                    CHECK_FALSE(slot.bounds.overlaps(layout.get_preview()));
            }
            const auto& preview = layout.get_preview();
            CHECK_FALSE(preview.empty());
            CHECK(preview.width() >= CELL);
            CHECK(area.contains(preview.getlt()));
            CHECK(area.contains(preview.getrb()));
        }
}

TEST_CASE("Equipment layout adds side columns when short and rejects points between slots")
{
    const Rectangle<int16_t> wide(0, 624, 0, 540), short_area(0, 524, 0, 140);
    const EquipInventoryLayout tall(wide, CELL, GAP, false), cramped(short_area, CELL, GAP, false);
    const auto columns = [](const EquipInventoryLayout& layout) {
        std::set<int> xs;
        for (const auto& slot : layout.get_slots())
            if (slot.bounds.l() < 100)
                xs.insert(slot.bounds.l());
        return xs.size();
    };
    CHECK(columns(tall) == 1);
    CHECK(columns(cramped) == 3);
    // Wider areas leave more room for the preview.
    CHECK(tall.get_preview().width() > cramped.get_preview().width());

    const auto& first = cramped.get_slots().front();
    CHECK(cramped.slot_at(first.bounds.getlt()) == &first);
    CHECK(cramped.slot_at({static_cast<int16_t>(first.bounds.r() + GAP / 2), first.bounds.get_vertical().center()}) == nullptr);
    CHECK(cramped.slot_at({first.bounds.get_horizontal().center(), static_cast<int16_t>(first.bounds.b() + GAP / 2)}) == nullptr);
    CHECK(cramped.slot_at({-1, -1}) == nullptr);
    CHECK(cramped.slot_at(cramped.get_preview().getlt()) == nullptr);

    // Too narrow for a preview: only the slots remain.
    const EquipInventoryLayout narrow({0, 300, 0, 140}, CELL, GAP, false);
    CHECK(narrow.get_slots().size() == 18);
    CHECK(narrow.get_preview().empty());
}

TEST_CASE("Character panel offers Equipment and Stats tabs and hands the Stats tab over")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    Panel panel(inventory);
    CHECK(panel.selected_tab() == 0);

    panel.render();
    CHECK(drawn("Character"));
    CHECK(drawn("Equipment"));
    CHECK(drawn("Stats"));
    CHECK(drawn("Cash"));
    for (size_t tab = 0; tab < 2; ++tab)
    {
        CHECK(panel.tab_area(tab).height() >= Constants::ui_pixels(Constants::touch_first() ? 44 : 40));
        CHECK(panel.tab_area(tab).width() >= Constants::ui_pixels(44));
    }

    // The active tab does nothing; Stats asks for the stats panel and stays on Equipment.
    panel.tap(panel.tab_area(0));
    CHECK(menus.empty());
    CHECK(panel.tap(panel.tab_area(1)));
    REQUIRE(menus.size() == 1);
    CHECK(menus[0] == KeyAction::CHARSTATS);
    CHECK(panel.selected_tab() == 0);
    viewport(800, 600);
}

TEST_CASE("Equipped items show their tooltip and empty slots, gaps and the preview clear it")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    dress(inventory);
    Panel panel(inventory);
    const auto top = panel.center(Equipslot::TOP);
    const auto weapon = panel.center(Equipslot::WEAPON);
    const auto empty = panel.center(Equipslot::PANTS);

    CHECK(panel.hover(top) == Cursor::CANGRAB);
    CHECK(tooltips == std::vector<std::string>{"equip:5"});
    CHECK(panel.hover(weapon) == Cursor::CANGRAB);
    CHECK(tooltips == std::vector<std::string>{"equip:11"});
    // Empty slots, gaps, and the preview show nothing.
    panel.hover(empty);
    CHECK(tooltips == std::vector<std::string>{"clear"});
    const auto gap = Point<int16_t>(panel.slots().get_slots().front().bounds.r() + GAP / 2, top.y());
    panel.hover(gap);
    CHECK(tooltips == std::vector<std::string>{"clear"});
    viewport(800, 600);
}

TEST_CASE("Double click unequips into a free bag slot and does nothing without one")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    dress(inventory);
    Panel panel(inventory);

    panel.doubleclick(panel.center(Equipslot::TOP));
    REQUIRE(packets.size() == 1);
    CHECK(opcode(packets[0]) == 71);
    const auto move = move_of(packets[0]);
    CHECK(move.type == InventoryType::EQUIP);
    CHECK(move.slot == -Equipslot::TOP);
    CHECK(move.action == 2);

    // Empty slot, gap, and outside the slots: no packet.
    packets.clear();
    panel.doubleclick(panel.center(Equipslot::PANTS));
    panel.doubleclick({0, 0});
    CHECK(packets.empty());

    // A full bag cannot take the item back.
    Inventory full;
    dress(full, 1);
    Panel crowded(full);
    crowded.doubleclick(crowded.center(Equipslot::TOP));
    CHECK(packets.empty());
    viewport(800, 600);
}

TEST_CASE("Dragging an equipped item unequips it on the stage or into a bag slot, and rejects invalid drops")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    dress(inventory);
    Panel panel(inventory);

    CHECK(panel.press(panel.center(Equipslot::PANTS)) != Cursor::GRABBING);
    CHECK(dragged.empty());

    CHECK(panel.press(panel.center(Equipslot::TOP)) == Cursor::GRABBING);
    REQUIRE(dragged.size() == 1);
    const Icon& icon = *dragged[0];
    panel.release(panel.center(Equipslot::TOP));

    icon.drop_on_stage();
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).slot == -Equipslot::TOP);
    CHECK(move_of(packets[0]).action == 0);

    packets.clear();
    icon.drop_on_items(InventoryType::EQUIP, Equipslot::NONE, 7, false);
    REQUIRE(packets.size() == 1);
    CHECK(move_of(packets[0]).action == 7);

    // Other bag tabs are not valid targets.
    packets.clear();
    icon.drop_on_items(InventoryType::USE, Equipslot::NONE, 7, false);
    CHECK(packets.empty());

    // Dropping on a matching equip dropped from the bag re-equips; a mismatch is ignored.
    icon.drop_on_items(InventoryType::EQUIP, Equipslot::TOP, 3, true);
    REQUIRE(equips.size() == 1);
    CHECK(equips[0] == std::make_pair<int16_t, Equipslot::Id>(3, Equipslot::TOP));
    icon.drop_on_items(InventoryType::EQUIP, Equipslot::PANTS, 3, true);
    CHECK(equips.size() == 1);
    viewport(800, 600);
}

TEST_CASE("Icons dropped on a slot reach that slot and drops outside the slots are ignored")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    Panel panel(inventory);
    std::vector<Equipslot::Id> log;
    const Icon icon(std::make_unique<DropRecorder>(log), Texture(), 1);

    panel.send_icon(icon, panel.center(Equipslot::SHOES));
    panel.send_icon(icon, panel.center(Equipslot::RING3));
    REQUIRE(log.size() == 2);
    CHECK(log[0] == Equipslot::SHOES);
    CHECK(log[1] == Equipslot::RING3);

    panel.send_icon(icon, {0, 0});
    panel.send_icon(icon, panel.slots().get_preview().getlt());
    CHECK(log.size() == 2);
    viewport(800, 600);
}

TEST_CASE("Cash toggle swaps to the cash layer and back")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    dress(inventory);
    Panel panel(inventory);
    const auto cap = panel.center(Equipslot::CAP);

    panel.hover(cap);
    CHECK(tooltips == std::vector<std::string>{"clear"});
    CHECK_FALSE(panel.showing_cash());

    const auto cancels = cancelled_drags;
    CHECK(panel.tap(panel.cash_area()));
    CHECK(panel.showing_cash());
    CHECK(cancelled_drags > cancels);
    panel.hover(cap);
    CHECK(tooltips == std::vector<std::string>{"equip:101"});
    // The normal top is not on the cash layer.
    panel.hover(panel.center(Equipslot::TOP));
    CHECK(tooltips == std::vector<std::string>{"clear"});
    CHECK(panel.slots().get_slots().front().inventory_slot == 101);

    CHECK(panel.tap(panel.cash_area()));
    CHECK_FALSE(panel.showing_cash());
    panel.hover(panel.center(Equipslot::TOP));
    CHECK(tooltips == std::vector<std::string>{"equip:5"});
    viewport(800, 600);
}

TEST_CASE("Inventory changes refresh equipment icons on the next update only for item moves")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
    inventory.set_slotmax(InventoryType::EQUIP, 24);
    Panel panel(inventory);
    const auto top = panel.center(Equipslot::TOP);

    panel.hover(top);
    CHECK(tooltips == std::vector<std::string>{"clear"});

    inventory.add_item(InventoryType::EQUIPPED, Equipslot::TOP, TOP, false, -1, 1, "", 0);
    // A count change is not an equipment move: icons stay as loaded.
    panel.modify(Equipslot::TOP, Inventory::CHANGECOUNT, 1);
    panel.update();
    panel.hover(top);
    CHECK(tooltips == std::vector<std::string>{"clear"});

    // Packet handlers only mark the panel; assets load in update.
    panel.modify(Equipslot::TOP, Inventory::ADD, 0);
    panel.hover(top);
    CHECK(tooltips == std::vector<std::string>{"clear"});
    const auto cancels = cancelled_drags;
    panel.update();
    CHECK(cancelled_drags == cancels + 1);
    panel.hover(top);
    CHECK(tooltips == std::vector<std::string>{"equip:5"});

    viewport(800, 600);
}

TEST_CASE("Close button and Escape close the panel, drop the drag and clear the tooltip")
{
    Assets assets;
    reset_doubles();
    viewport(1280, 720);
    Inventory inventory;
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
    CHECK(cancelled_drags == base + 3);
    viewport(800, 600);
}

TEST_CASE("Equipment slots stay inside the panel at compact and desktop sizes")
{
    Assets assets;
    reset_doubles();
    Inventory inventory;
    dress(inventory);
    for (const auto& size : {Point<int16_t>(568, 320), Point<int16_t>(1280, 720)})
    {
        CAPTURE(size.x());
        viewport(size.x(), size.y(), size.x() == 568);
        Panel panel(inventory);
        panel.render();
        const auto content = panel.content();
        CHECK_FALSE(panel.slots().get_preview().empty());
        CHECK(panel.slots().get_preview().height() >= Constants::ui_pixels(40));
        for (const auto& slot : panel.slots().get_slots())
        {
            CHECK(slot.bounds.width() >= 36);
            CHECK(content.contains(slot.bounds.getlt()));
            CHECK(content.contains(slot.bounds.getrb()));
        }
        const auto cash = panel.cash_area();
        CHECK(cash.height() >= Constants::ui_pixels(44));
        CHECK(content.contains(cash.getlt()));
        CHECK(content.contains(cash.getrb()));
        for (const auto& slot : panel.slots().get_slots())
            CHECK_FALSE(slot.bounds.overlaps(cash));
        snapshot(artifact("equipment-" + std::to_string(size.x()) + ".ppm"), size.x(), size.y());
    }
    viewport(800, 600);
}
