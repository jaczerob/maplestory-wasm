//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UIStorage.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/Packets/NpcInteractionPackets.h"

#include <algorithm>
#include <limits>
#include <string>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double PAD = 12;
        constexpr double GAP = 8;
        constexpr double CHIP = 28;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::vector<std::string> labels()
        {
            return {ITEM_TAB_LABELS.begin(), ITEM_TAB_LABELS.end()};
        }

        // Chip of label's width at the right of a row, vertically centred.
        Rect chip_at(const Rect& row, int right, const Text& label)
        {
            const int chip = px(CHIP), top = row.get_vertical().center() - chip / 2;
            return make_rect(std::max<int>(row.l(), right - chip_width(label, false)), right, top, top + chip);
        }
    }

    UIStorage::UIStorage(const Inventory& in_inventory)
        : UIPanel("Storage", labels()), inventory(in_inventory),
          storage_label(Text::A12B, Text::LEFT, Text::WHITE, "Storage"),
          inventory_label(Text::A12B, Text::LEFT, Text::WHITE, "Bag"),
          storage_mesos(Text::A11B, Text::LEFT, Text::WHITE), carried_mesos(Text::A11B, Text::LEFT, Text::WHITE),
          slots_label(Text::A11B, Text::LEFT, Text::WHITE)
    {
        buttons[TAKE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Retrieve");
        buttons[SORT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Sort", PanelButton::TERTIARY);
        buttons[TAKE_MESOS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Withdraw", PanelButton::SECONDARY);
        buttons[STORE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Store");
        buttons[STORE_MESOS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Deposit", PanelButton::SECONDARY);
        refresh_inventory_tab();
        active = false;
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIStorage::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto button = [this](uint16_t id) { return static_cast<PanelButton*>(buttons[id].get()); };
        const auto columns = panes({50, 50});
        views = {columns[0], columns[1]};
        SlotGrid* grids[] = {&stored, &carried};
        for (size_t i = 0; i < views.size(); ++i)
        {
            // A mesos row with its button, the grid, and a footer of item actions.
            const auto inner = make_rect(views[i].l() + pad, views[i].r() - pad, views[i].t() + pad, views[i].b() - pad);
            const auto top = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + target);
            const auto footer = make_rect(inner.l(), inner.r(), inner.b() - target, inner.b());
            PanelButton::place_row({button(i == 0 ? TAKE_MESOS : STORE_MESOS)}, rel(top));
            grids[i]->set_area(make_rect(inner.l(), inner.r(), top.b() + gap, footer.t() - gap));
            if (i == 0) PanelButton::place_row({button(TAKE), button(SORT)}, rel(footer));
            else PanelButton::place_row({button(STORE)}, rel(footer));
        }
    }

    void UIStorage::draw_content(float) const
    {
        UIStyle::draw_rounded(views[1], 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(views[1].l(), views[1].l() + 1, views[1].t(), views[1].b()), 0, UIStyle::DIVIDER);
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const uint16_t mesos_buttons[] = {TAKE_MESOS, STORE_MESOS};
        const Text* titles[] = {&storage_label, &inventory_label};
        const Text* mesos[] = {&storage_mesos, &carried_mesos};
        for (size_t i = 0; i < views.size(); ++i)
        {
            const auto row = make_rect(views[i].l() + pad, views[i].r() - pad, views[i].t() + pad,
                views[i].t() + pad + target);
            draw_text_in(*titles[i], row, Text::LEFT, UIStyle::TEXT);
            draw_chip(chip_at(row, buttons.at(mesos_buttons[i])->bounds(position).l() - gap, *mesos[i]), *mesos[i]);
        }
        const auto footer = make_rect(views[0].l() + pad, views[0].r() - pad, views[0].b() - pad - target,
            views[0].b() - pad);
        draw_chip(chip_at(footer, footer.l() + chip_width(slots_label, false), slots_label), slots_label);
        stored.draw();
        carried.draw();
    }

    void UIStorage::update()
    {
        UIPanel::update();
        const auto tab = current_tab();
        if (stale)
        {
            stale = false;
            std::vector<SlotGrid::Slot> slots_shown;
            for (const auto& entry : storage_items[tab])
                slots_shown.push_back({ItemData::get(entry.itemid).get_icon(false),
                    tab == InventoryType::EQUIP ? 0 : entry.count});
            stored.set_slots(slots_shown);
            slots_shown.clear();
            for (const auto& item : carried_items)
                slots_shown.push_back({ItemData::get(item.id).get_icon(false), tab == InventoryType::EQUIP ? 0 : item.count});
            carried.set_slots(slots_shown);
        }

        size_t used = 0;
        for (auto type : ITEM_TABS)
            used += storage_items[type].size();
        const auto show = [](Text& label, const std::string& text) {
            if (label.get_text() != text) label.change_text(text);
        };
        show(slots_label, std::to_string(used) + " / " + std::to_string(slots));
        show(storage_mesos, PanelList::mesos(storage_meso));
        show(carried_mesos, PanelList::mesos(inventory.get_meso()));
        refresh_actions();
    }

    void UIStorage::refresh_actions()
    {
        const auto button = [this](uint16_t id) -> PanelButton& { return static_cast<PanelButton&>(*buttons[id]); };
        button(TAKE).set_enabled(stored.selected() >= 0);
        button(STORE).set_enabled(carried.selected() >= 0);
        button(TAKE_MESOS).set_enabled(storage_meso > 0);
        button(STORE_MESOS).set_enabled(inventory.get_meso() > 0);
    }

    UIElement::CursorResult UIStorage::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        for (auto* grid : {&stored, &carried})
            if (grid->cursor(cursorpos, pressed))
            {
                clear_tooltip();
                return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }

        for (const bool storage_side : {true, false})
        {
            auto& grid = storage_side ? stored : carried;
            const int slot = grid.slot_at(cursorpos);
            if (slot < 0) continue;
            if (!pressed)
            {
                show_item(slot, storage_side);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second click on the selection confirms on desktop; touch requires Retrieve or Store.
                row_press = press;
                clear_tooltip();
                const bool again = slot == grid.selected();
                grid.select(slot);
                (storage_side ? carried : stored).select(-1);
                refresh_actions();
                if (again && !Constants::touch_first())
                    storage_side ? request_take_selected() : request_store_selected();
            }
            return {Cursor::CLICKING, true};
        }

        clear_tooltip();
        return UIPanel::send_window_cursor(pressed, cursorpos);
    }

    bool UIStorage::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (stored.cursor(cursorpos, down) || carried.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIStorage::send_scroll(double yoffset)
    {
        clear_tooltip();
        if (views[0].contains(last_cursor))
            stored.scroll_wheel(yoffset);
        else if (views[1].contains(last_cursor))
            carried.scroll_wheel(yoffset);
    }

    void UIStorage::rightclick(Point<int16_t> cursorpos)
    {
        if (Constants::touch_first()) return;

        for (const bool storage_side : {true, false})
        {
            auto& grid = storage_side ? stored : carried;
            const int slot = grid.slot_at(cursorpos);
            if (slot < 0) continue;
            grid.select(slot);
            (storage_side ? carried : stored).select(-1);
            storage_side ? request_take_selected() : request_store_selected();
            return;
        }
    }

    void UIStorage::open(int32_t, uint8_t new_slots, int32_t meso)
    {
        slots = new_slots;
        storage_meso = meso;
        for (auto type : ITEM_TABS)
            storage_items[type].clear();
        stored.reset();
        carried.reset();
        refresh_inventory_tab();
        UIPanel::open();
    }

    void UIStorage::close()
    {
        clear_tooltip();
        stored.select(-1);
        carried.select(-1);
        UIPanel::close();
        StorageActionPacket::leave().dispatch();
    }

    void UIStorage::set_items_for_all(const EnumMap<InventoryType::Id, std::vector<ItemEntry>>& items)
    {
        for (auto type : ITEM_TABS)
            storage_items[type] = items[type];
        stale = true;
    }

    void UIStorage::set_items_for_tab(InventoryType::Id type, const std::vector<ItemEntry>& items)
    {
        storage_items[type] = items;
        stale = true;
    }

    void UIStorage::set_slots(uint8_t value)
    {
        slots = value;
    }

    void UIStorage::set_meso(int32_t meso)
    {
        storage_meso = meso;
    }

    void UIStorage::modify(InventoryType::Id type)
    {
        if (type == current_tab())
            refresh_inventory_tab();
    }

    void UIStorage::tab_changed(size_t)
    {
        clear_tooltip();
        stored.reset();
        carried.reset();
        refresh_inventory_tab();
    }

    Button::State UIStorage::button_pressed(uint16_t buttonid)
    {
        clear_tooltip();
        switch (buttonid)
        {
        case TAKE:
            request_take_selected();
            break;
        case STORE:
            request_store_selected();
            break;
        case SORT:
            StorageActionPacket::sort().dispatch();
            break;
        case TAKE_MESOS:
            request_meso_change(false);
            break;
        case STORE_MESOS:
            request_meso_change(true);
            break;
        default:
            break;
        }
        refresh_actions();
        return buttons[buttonid]->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    void UIStorage::clear_tooltip()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
    }

    void UIStorage::show_item(int index, bool storage_side)
    {
        const auto& items = storage_items[current_tab()];
        if (storage_side && index < static_cast<int>(items.size()))
            UI::get().show_item(Tooltip::SHOP, items[index].itemid);
        else if (!storage_side && index < static_cast<int>(carried_items.size()))
            UI::get().show_item(Tooltip::SHOP, carried_items[index].id);
        else
            clear_tooltip();
    }

    void UIStorage::refresh_inventory_tab()
    {
        carried_items = inventory_items(inventory, current_tab());
        stale = true;
    }

    void UIStorage::request_take_selected()
    {
        const int selection = stored.selected();
        if (selection < 0 || selection >= static_cast<int>(storage_items[current_tab()].size()))
            return;

        if (Constants::touch_first()) stored.select(-1);
        StorageActionPacket(current_tab(), static_cast<uint8_t>(selection)).dispatch();
    }

    void UIStorage::request_store_selected()
    {
        const int selection = carried.selected();
        if (selection < 0 || selection >= static_cast<int>(carried_items.size()))
            return;

        const InventoryItem entry = carried_items[selection];
        const int32_t max_quantity = std::max<int32_t>(1, entry.count);
        if (current_tab() != InventoryType::EQUIP && max_quantity > 1)
        {
            auto on_enter = [this, entry](int32_t quantity) {
                if (Constants::touch_first()) carried.select(-1);
                StorageActionPacket(entry.slot, entry.id, quantity).dispatch();
            };
            UI::get().emplace<UIEnterNumber>("How many would you like to store?", on_enter, 1, max_quantity, 1, entry.id,
                "Store");
            return;
        }

        if (Constants::touch_first()) carried.select(-1);
        StorageActionPacket(entry.slot, entry.id, 1).dispatch();
    }

    void UIStorage::request_meso_change(bool store_to_storage)
    {
        int32_t max_value = 0;
        if (store_to_storage)
        {
            const int64_t capped = std::min<int64_t>(inventory.get_meso(), std::numeric_limits<int32_t>::max());
            max_value = static_cast<int32_t>(std::max<int64_t>(0, capped));
        }
        else
        {
            max_value = std::max<int32_t>(0, storage_meso);
        }

        if (max_value <= 0)
            return;

        auto on_enter = [store_to_storage](int32_t amount) {
            StorageActionPacket(store_to_storage ? -amount : amount).dispatch();
        };
        UI::get().emplace<UIEnterNumber>(
            store_to_storage ? "How many mesos would you like to store?" : "How many mesos would you like to take out?",
            on_enter, 1, max_value, 1, 0, store_to_storage ? "Deposit" : "Withdraw");
    }
}
