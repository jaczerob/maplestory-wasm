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
#include "UIItemInventory.h"

#include "UIKeyConfig.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/InventoryPackets.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <array>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double CELL = 40;
        constexpr double GAP = 4;
        constexpr double TARGET = 44;
        constexpr double BAR = 20;
        constexpr double ACTION_WIDTH = 96;
        constexpr double FOOTER_GAP = 8;
        // Item icons are 32 UI pixels wide, so a cell never shrinks below this.
        constexpr int16_t MIN_CELL = 36;
        constexpr int16_t ICON = 32;

        // Panel tab order.
        constexpr std::array<InventoryType::Id, 5> TABS{InventoryType::EQUIP, InventoryType::USE,
            InventoryType::SETUP, InventoryType::ETC, InventoryType::CASH};

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    UIItemInventory::UIItemInventory(const Inventory& invent)
        : UIPanel("Inventory", {"Equip", "Use", "Setup", "Etc", "Cash"}), inventory(invent),
          mesolabel(Text::A11M, Text::LEFT, Text::SLATE)
    {
        buttons[BT_GATHER] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Gather", PanelButton::SECONDARY);
        buttons[BT_SORT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Sort", PanelButton::SECONDARY);
        buttons[BT_SORT]->set_active(false);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    InventoryType::Id UIItemInventory::current_tab() const
    {
        return TABS[selected_tab()];
    }

    void UIItemInventory::load_art()
    {
        projectile = Texture(nl::nx::ui["UIWindow2.img"]["Item"]["activeIcon"]);
    }

    void UIItemInventory::layout_content()
    {
        const auto area = content();
        const int16_t target = px(TARGET), bar = px(BAR);
        gap = px(GAP);
        cell = std::max(px(CELL), MIN_CELL);
        footer = {area.l(), area.r(), static_cast<int16_t>(area.b() - target), area.b()};
        const Rectangle<int16_t> grid(area.l(), static_cast<int16_t>(area.r() - bar - gap), area.t(),
            static_cast<int16_t>(std::max<int>(area.t(), footer.t() - px(FOOTER_GAP))));

        const int pitch = cell + gap;
        cols = std::max<int>(1, (grid.width() + gap) / pitch);
        rows = std::max<int>(1, (grid.height() + gap) / pitch);
        const int grid_width = static_cast<int>(cols) * pitch - gap;
        origin = {static_cast<int16_t>(grid.l() + (grid.width() - grid_width) / 2), grid.t()};

        scroll.set_extent((inventory.get_slotmax(current_tab()) + cols - 1) / cols, rows);
        scroll.set_area({static_cast<int16_t>(grid.r() + gap), area.r(), grid.t(),
            static_cast<int16_t>(grid.t() + rows * pitch - gap)});

        const Rectangle<int16_t> action(static_cast<int16_t>(footer.r() - px(ACTION_WIDTH)), footer.r(), footer.t(),
            footer.b());
        for (uint16_t id : {BT_GATHER, BT_SORT})
            static_cast<PanelButton&>(*buttons.at(id)).set_area({action.getlt() - position, action.getrb() - position});
    }

    Rectangle<int16_t> UIItemInventory::slot_bounds(int16_t slot) const
    {
        if (slot < 1 || slot > inventory.get_slotmax(current_tab()))
            return {};
        const size_t index = slot - 1, row = index / cols;
        if (row < scroll.first() || row >= scroll.first() + rows)
            return {};
        const int pitch = cell + gap;
        const auto x = static_cast<int16_t>(origin.x() + static_cast<int>(index % cols) * pitch);
        const auto y = static_cast<int16_t>(origin.y() + static_cast<int>(row - scroll.first()) * pitch);
        return {x, static_cast<int16_t>(x + cell), y, static_cast<int16_t>(y + cell)};
    }

    int16_t UIItemInventory::slot_at(Point<int16_t> pos) const
    {
        const int dx = pos.x() - origin.x(), dy = pos.y() - origin.y(), pitch = cell + gap;
        if (dx < 0 || dy < 0 || dx % pitch >= cell || dy % pitch >= cell)
            return 0;
        const size_t col = dx / pitch, row = dy / pitch;
        if (col >= cols || row >= rows)
            return 0;
        const size_t slot = (scroll.first() + row) * cols + col + 1;
        return slot <= inventory.get_slotmax(current_tab()) ? static_cast<int16_t>(slot) : 0;
    }

    Point<int16_t> UIItemInventory::icon_position(int16_t slot) const
    {
        return slot_bounds(slot).getlt() + Point<int16_t>((cell - ICON) / 2, (cell - ICON) / 2);
    }

    void UIItemInventory::draw_content(float) const
    {
        const auto tab = current_tab();
        const int16_t slotmax = inventory.get_slotmax(tab);
        const int16_t bulletslot = inventory.get_bulletslot();
        for (size_t row = 0; row < rows; ++row)
            for (size_t col = 0; col < cols; ++col)
            {
                const auto slot = static_cast<int16_t>((scroll.first() + row) * cols + col + 1);
                if (slot > slotmax) break;

                const auto box = slot_bounds(slot);
                const bool fresh = newtab == tab && newslot == slot;
                UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::SLOT);
                if (fresh) UIStyle::draw_outline(box, UIStyle::SLOT_RADIUS, 2, UIStyle::ORANGE);
                if (auto icon = icons.find(slot); icon != icons.end())
                    icon->second->draw(icon_position(slot));
                if (tab == InventoryType::USE && slot == bulletslot)
                    projectile.draw({box.getlt()});
            }

        scroll.draw();
        draw_text_in(mesolabel, footer, Text::LEFT);
    }

    void UIItemInventory::update()
    {
        UIPanel::update();
        if (stale)
        {
            stale = false;
            UI::get().cancel_drag();
            layout_content();
            load_icons();
        }

        std::string mesostr = std::to_string(inventory.get_meso());
        string_format::split_number(mesostr);
        mesolabel.change_text("Mesos  " + mesostr);
    }

    void UIItemInventory::update_slot(int16_t slot)
    {
        const auto tab = current_tab();
        if (int32_t item_id = inventory.get_item_id(tab, slot))
        {
            const int32_t count = tab == InventoryType::EQUIP ? -1 : inventory.get_item_count(tab, slot);
            icons[slot] = std::make_unique<Icon>(
                std::make_unique<ItemIcon>(tab, inventory.find_equipslot(item_id), slot, item_id, inventory),
                ItemData::get(item_id).get_icon(false), count);
        }
        else
            icons.erase(slot);
    }

    void UIItemInventory::load_icons()
    {
        icons.clear();
        const int16_t numslots = inventory.get_slotmax(current_tab());
        for (int16_t i = 1; i <= numslots; ++i)
            update_slot(i);
    }

    void UIItemInventory::tab_changed(size_t)
    {
        UI::get().cancel_drag();
        clear_tooltip();
        if (newtab == current_tab())
        {
            newtab = InventoryType::NONE;
            newslot = 0;
        }
        scroll.reset();
        layout_content();
        load_icons();
        enable_gather();
    }

    Button::State UIItemInventory::button_pressed(uint16_t buttonid)
    {
        if (buttonid == BT_GATHER)
            GatherItemsPacket(current_tab()).dispatch();
        else if (buttonid == BT_SORT)
            SortItemsPacket(current_tab()).dispatch();
        return Button::NORMAL;
    }

    void UIItemInventory::doubleclick(Point<int16_t> cursorpos)
    {
        const int16_t slot = slot_at(cursorpos);
        if (!icons.count(slot))
            return;

        if (int32_t item_id = inventory.get_item_id(current_tab(), slot))
        {
            switch (current_tab())
            {
            case InventoryType::EQUIP:
                Stage::get().get_player().equip_item(slot, inventory.find_equipslot(item_id));
                break;
            case InventoryType::USE:
                if (item_id / 10000 != 204 && item_id / 10000 != 206 && item_id / 10000 != 207)
                    UseItemPacket(slot, item_id).dispatch();
                break;
            default:
                break;
            }
        }
    }

    void UIItemInventory::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        const int16_t slot = slot_at(cursorpos);
        if (slot <= 0)
            return;

        const auto tab = current_tab();
        const bool equip = inventory.get_item_id(tab, slot) && tab == InventoryType::EQUIP;
        icon.drop_on_items(tab, equip ? inventory.find_equipslot(inventory.get_item_id(tab, slot)) : Equipslot::NONE,
            slot, equip);
    }

    UIElement::CursorResult UIItemInventory::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, pressed))
        {
            clear_tooltip();
            return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }

        const int16_t slot = slot_at(cursorpos);
        if (Icon* icon = get_icon(slot))
        {
            if (pressed)
            {
                icon->start_drag(cursorpos - icon_position(slot));
                UI::get().drag_icon(icon);
                clear_tooltip();
                return {Cursor::GRABBING, true};
            }
            show_item(slot);
            return {Cursor::CANGRAB, true};
        }

        clear_tooltip();
        return UIPanel::send_window_cursor(pressed, cursorpos);
    }

    bool UIItemInventory::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIItemInventory::modify(InventoryType::Id type, int16_t slot, int8_t mode, int16_t arg)
    {
        if (slot <= 0)
            return;

        if (type == current_tab())
        {
            switch (mode)
            {
            case Inventory::ADD:
            case Inventory::REMOVE:
                stale = true;
                break;
            case Inventory::SWAP:
                stale = stale || arg != slot;
                break;
            case Inventory::CHANGECOUNT:
            case Inventory::ADDCOUNT:
                if (auto icon = get_icon(slot))
                    icon->set_count(arg);
                break;
            }
        }

        switch (mode)
        {
        case Inventory::ADD:
        case Inventory::ADDCOUNT:
            newtab = type;
            newslot = slot;
            break;
        case Inventory::CHANGECOUNT:
        case Inventory::SWAP:
        case Inventory::REMOVE:
            if (newslot == slot && newtab == type)
            {
                newslot = 0;
                newtab = InventoryType::NONE;
            }
            break;
        }
    }

    void UIItemInventory::enable_sort()
    {
        buttons[BT_GATHER]->set_active(false);
        buttons[BT_SORT]->set_active(true);
        buttons[BT_SORT]->set_state(Button::NORMAL);
    }

    void UIItemInventory::enable_gather()
    {
        buttons[BT_SORT]->set_active(false);
        buttons[BT_GATHER]->set_active(true);
        buttons[BT_GATHER]->set_state(Button::NORMAL);
    }

    void UIItemInventory::toggle_active()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        UIPanel::toggle_active();
    }

    void UIItemInventory::close()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        UIPanel::close();
    }

    void UIItemInventory::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        clear_tooltip();
    }

    void UIItemInventory::show_item(int16_t slot)
    {
        if (current_tab() == InventoryType::EQUIP)
            UI::get().show_equip(Tooltip::ITEMINVENTORY, slot);
        else
            UI::get().show_item(Tooltip::ITEMINVENTORY, inventory.get_item_id(current_tab(), slot));
    }

    void UIItemInventory::clear_tooltip()
    {
        UI::get().clear_tooltip(Tooltip::ITEMINVENTORY);
    }

    Icon* UIItemInventory::get_icon(int16_t slot)
    {
        auto iter = icons.find(slot);
        return iter != icons.end() ? iter->second.get() : nullptr;
    }

    UIItemInventory::ItemIcon::ItemIcon(InventoryType::Id st, Equipslot::Id eqs, int16_t s, int32_t id,
        const Inventory& invent) : sourcetab(st), eqsource(eqs), source(s), item_id(id), inventory(invent) {}

    void UIItemInventory::ItemIcon::drop_on_stage() const
    {
        // Stacks ask how many to drop; single items drop at once.
        const int32_t count = sourcetab == InventoryType::EQUIP ? 1 : inventory.get_item_count(sourcetab, source);
        if (count <= 1)
        {
            MoveItemPacket(sourcetab, source, 0, 1).dispatch();
            return;
        }

        UI::get().emplace<UIEnterNumber>("How many would you like to drop?",
            [tab = sourcetab, slot = source](int32_t quantity) { MoveItemPacket(tab, slot, 0, quantity).dispatch(); },
            1, count, 1);
    }

    void UIItemInventory::ItemIcon::drop_on_equips(Equipslot::Id eqslot) const
    {
        switch (sourcetab)
        {
        case InventoryType::EQUIP:
            if (eqsource == eqslot)
            {
                Stage::get().get_player().equip_item(source, eqslot);
            }
            break;
        case InventoryType::USE:
            ScrollEquipPacket(source, eqslot).dispatch();
            break;
        default:
            break;
        }
    }

    void UIItemInventory::ItemIcon::drop_on_items(InventoryType::Id tab, Equipslot::Id, int16_t slot, bool) const
    {
        if (tab != sourcetab || slot == source)
            return;

        MoveItemPacket(tab, source, slot, 1).dispatch();
    }

    void UIItemInventory::ItemIcon::drop_on_bindings(Point<int16_t> cursorposition, bool remove) const
    {
        if (sourcetab != InventoryType::USE && sourcetab != InventoryType::SETUP)
            return;

        if (auto keyconfig = UI::get().get_element<UIKeyConfig>())
        {
            Keyboard::Mapping mapping{ KeyType::ITEM, item_id };
            if (remove)
                keyconfig->unstage_mapping(mapping);
            else
                keyconfig->stage_mapping(cursorposition, mapping);
        }
    }

    Keyboard::Mapping UIItemInventory::ItemIcon::get_key_mapping() const
    {
        if (sourcetab == InventoryType::USE || sourcetab == InventoryType::SETUP)
            return { KeyType::ITEM, item_id };

        return {};
    }
}
