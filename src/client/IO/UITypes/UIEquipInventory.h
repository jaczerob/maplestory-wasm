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
#pragma once
#include "../Components/EquipInventoryLayout.h"
#include "../Components/Icon.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Graphics/Text.h"
#include "../../Template/EnumMap.h"

#include <memory>
#include <vector>

namespace jrc
{
    // Equipped slots of the Bag (UIItemInventory): two columns on each side of the character preview. An empty
    // slot shows a faint outline of its item type.
    // Owned by the Bag; inventory packets reach it through UIItemInventory::get_equips.
    class UIEquipInventory
    {
    public:
        explicit UIEquipInventory(const Inventory& inventory);

        // Lays the slots out in area (screen pixels).
        void layout(const Rectangle<int16_t>& area, int16_t cell, int16_t gap);
        // Reloads the icons after a change, dropping any drag first.
        void update();
        // Marks the slots at the EQUIPPED addresses selected and hovered (0 for none).
        void draw(int16_t selected, int16_t hovered) const;

        // Equipped slots changed; icons reload on the next update.
        void modify(int16_t pos, int8_t mode, int16_t arg);
        // Shows the normal, cash or a pet's ability layer.
        void set_layer(EquipInventoryLayout::Layer layer, size_t pet = 0);
        bool showing_cash() const { return layer == EquipInventoryLayout::CASH; }
        EquipInventoryLayout::Layer get_layer() const { return layer; }

        const EquipInventoryLayout& slots() const { return grid; }
        // Worn item's drag icon, or null.
        Icon* icon(Equipslot::Id slot) const;

    private:
        class EquipIcon : public Icon::Type
        {
        public:
            EquipIcon(int16_t source, const Inventory& inventory);

            void drop_on_stage() const override;
            void drop_on_equips(Equipslot::Id) const override {}
            void drop_on_items(InventoryType::Id tab, Equipslot::Id eqslot, int16_t slot, bool equip) const override;

        private:
            int16_t source;
            const Inventory& inventory;
        };

        struct Worn
        {
            std::unique_ptr<Icon> icon;
            Texture texture;
        };

        const Inventory& inventory;
        EquipInventoryLayout grid;
        Rectangle<int16_t> area;
        int16_t cell = 0;
        int16_t gap = 0;
        EnumMap<Equipslot::Id, Worn> worn;
        Text no_count;
        EquipInventoryLayout::Layer layer = EquipInventoryLayout::NORMAL;
        size_t pet = 0;
        bool stale = true;
    };
}
