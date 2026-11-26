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
#include "../Components/PanelShell.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Template/EnumMap.h"

namespace jrc
{
    class CharLook;

    // Equipment tab of the Character panel: slots around the character preview.
    // The Stats tab hands over to UIStatsinfo.
    class UIEquipInventory : public UIPanel
    {
    public:
        static constexpr Type TYPE = EQUIPINVENTORY;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // The preview is skipped without a look.
        UIEquipInventory(const Inventory& inventory, const CharLook* look = nullptr);

        void update() override;
        void toggle_active() override;
        void doubleclick(Point<int16_t> position) override;
        void send_icon(const Icon& icon, Point<int16_t> position) override;

        // Equipped slots changed; icons reload on the next update.
        void modify(int16_t pos, int8_t mode, int16_t arg);

    protected:
        enum Buttons : uint16_t { BT_CASH };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> position) override;

        const EquipInventoryLayout& slots() const { return layout; }
        bool showing_cash() const { return cash; }

    private:
        void clear_tooltip();
        void load_icons();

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

        const Inventory& inventory;
        const CharLook* look;

        EquipInventoryLayout layout;
        std::vector<Text> labels;
        EnumMap<Equipslot::Id, std::unique_ptr<Icon>> icons;
        bool cash = false;
        bool stale = true;
    };
}
