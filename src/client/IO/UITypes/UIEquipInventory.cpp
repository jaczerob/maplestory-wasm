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
#include "UIEquipInventory.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/InventoryPackets.h"

namespace jrc
{
    UIEquipInventory::UIEquipInventory(const Inventory& invent) : inventory(invent) {}

    void UIEquipInventory::layout(const Rectangle<int16_t>& bounds, int16_t cell_size, int16_t spacing)
    {
        area = bounds;
        cell = cell_size;
        gap = spacing;
        grid = EquipInventoryLayout(area, cell, gap, cash);
        labels.clear();
        for (const auto& slot : grid.get_slots())
            labels.emplace_back(Text::A12M, Text::LEFT, Text::WHITE, slot.label);
    }

    void UIEquipInventory::update()
    {
        if (!stale) return;
        stale = false;
        // Release the dragged icon before replacing the slot objects that own it.
        UI::get().cancel_drag();
        worn.clear();
        for (const auto& slot : grid.get_slots())
            if (int32_t item_id = inventory.get_item_id(InventoryType::EQUIPPED, slot.inventory_slot))
            {
                const Texture& texture = ItemData::get(item_id).get_icon(false);
                worn[slot.equip_slot] = {std::make_unique<Icon>(
                    std::make_unique<EquipIcon>(slot.inventory_slot, inventory), texture, -1), texture};
            }
    }

    void UIEquipInventory::draw(int16_t selected, int16_t hovered) const
    {
        const auto& slots = grid.get_slots();
        for (size_t i = 0; i < slots.size(); ++i)
        {
            const auto& slot = slots[i];
            const auto& item = worn[slot.equip_slot];
            const bool marked = item.icon && slot.inventory_slot == selected;
            draw_slot(slot.bounds, item.texture, no_count, marked);
            if (!item.icon)
                draw_text_in(labels[i], slot.bounds, Text::CENTER, UIStyle::TEXT_MUTED);
            else if (!marked && slot.inventory_slot == hovered)
                draw_hover(slot.bounds);
        }
    }

    void UIEquipInventory::modify(int16_t, int8_t mode, int16_t)
    {
        // Moves can replace both a normal and a cash slot in one response, so
        // the committed inventory is read again on the next update.
        if (mode == Inventory::ADD || mode == Inventory::SWAP || mode == Inventory::REMOVE)
            stale = true;
    }

    void UIEquipInventory::toggle_cash()
    {
        cash = !cash;
        layout(area, cell, gap);
        stale = true;
    }

    Icon* UIEquipInventory::icon(Equipslot::Id slot) const
    {
        return worn[slot].icon.get();
    }

    UIEquipInventory::EquipIcon::EquipIcon(int16_t slot, const Inventory& invent) : source(slot), inventory(invent) {}

    void UIEquipInventory::EquipIcon::drop_on_stage() const
    {
        UnequipItemPacket(source, 0).dispatch();
    }

    void UIEquipInventory::EquipIcon::drop_on_items(InventoryType::Id tab, Equipslot::Id eqslot, int16_t slot, bool equip) const
    {
        if (tab != InventoryType::EQUIP)
            return;
        if (equip)
        {
            if (eqslot == source % 100)
            {
                Stage::get().get_player().equip_item(slot, eqslot);
            }
        }
        else
            UnequipItemPacket(source, slot).dispatch();
    }
}
