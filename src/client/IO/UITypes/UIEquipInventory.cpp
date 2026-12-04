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
#include "../Components/UIStyle.h"

#include "../../Data/EquipData.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/InventoryCommands.h"
#include "../../Net/PetRules.h"

namespace jrc
{
    namespace
    {
        // TEXT_MUTED at 35 %.
        constexpr Color EMPTY_GLYPH = UIStyle::TEXT_MUTED * Color(1.0f, 1.0f, 1.0f, 0.35f);
    }

    UIEquipInventory::UIEquipInventory(const Inventory& invent) : inventory(invent) {}

    void UIEquipInventory::layout(const Rectangle<int16_t>& bounds, int16_t cell_size, int16_t spacing)
    {
        area = bounds;
        cell = cell_size;
        gap = spacing;
        grid = EquipInventoryLayout(area, cell, gap, layer, pet);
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
        for (const auto& slot : grid.get_slots())
        {
            const auto& item = worn[slot.equip_slot];
            const bool marked = item.icon && slot.inventory_slot == selected;
            draw_slot(slot.bounds, item.texture, no_count, marked);
            if (!item.icon)
                UIIcons::draw_glyph(slot.glyph, slot.bounds, EMPTY_GLYPH);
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

    void UIEquipInventory::set_layer(EquipInventoryLayout::Layer shown, size_t ordinal)
    {
        layer = shown;
        pet = ordinal;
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
        inventory_commands::unequip(source, 0);
    }

    void UIEquipInventory::EquipIcon::drop_on_items(InventoryType::Id tab, Equipslot::Id eqslot, int16_t slot, bool equip) const
    {
        if (tab != InventoryType::EQUIP)
            return;
        if (equip)
        {
            // A pet's ability slot takes any item with that ability, not only the lead pet's.
            const auto worn = static_cast<Equipslot::Id>(source % 100);
            const auto ability = pets::slot_ability(worn);
            if (eqslot == worn || (ability != pets::Ability::NONE &&
                EquipData::get(inventory.get_item_id(InventoryType::EQUIP, slot)).get_pet_ability() == ability))
            {
                Stage::get().get_player().equip_item(slot, worn);
            }
        }
        else
            inventory_commands::unequip(source, slot);
    }
}
