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
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Character/Look/CharLook.h"
#include "../../Graphics/Text.h"

#include <array>
#include <vector>

namespace jrc
{
    // NPC shop: the merchant's stock with Buy beside the player's inventory tabs with Sell and Recharge.
    class UIShop : public UIPanel
    {
    public:
        static constexpr Type TYPE = SHOP;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = true;

        UIShop(const CharLook& charlook, const Inventory& inventory);

        void update() override;
        void send_scroll(double yoffset) override;
        void rightclick(Point<int16_t> cursorpos) override;

        // Packet handlers: these open and fill the shop without reading NX data.
        void reset(int32_t npcid);
        void add_item(int32_t id, int32_t price,
            int32_t pitch, int32_t time, int16_t buyable);
        void add_rechargable(int32_t id, int32_t price, int32_t pitch,
            int32_t time, int16_t chargeprice, int16_t buyable);

        void modify(InventoryType::Id type);
#ifdef JOURNEY_HEADLESS_BOT
        std::vector<int32_t> bot_stock() const;
        bool bot_buy(int32_t id);
        bool bot_sell(int32_t id);
#endif

    protected:
        enum Buttons : uint16_t { BUY, SELL, RECHARGE, TAB0 };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        InventoryType::Id sell_tab() const { return tab; }
        void change_tab(InventoryType::Id tab);
        PanelList merchant;
        PanelList owned;

    private:
        struct Offer
        {
            int32_t id;
            int32_t price;
            int16_t buyable;
        };

        void buy() const;
        void sell() const;
        void recharge() const;
        bool can_recharge() const;
        void refresh_actions();
        void show_item(int index, bool merchant_side);
        void clear_tooltip();

        const Inventory& inventory;
        std::vector<Offer> offers;
        std::vector<InventoryItem> items;
        InventoryType::Id tab = InventoryType::EQUIP;
        Text mesolabel;
        Text merchant_title;
        // Merchant and inventory views, and the merchant footer holding mesos and Buy.
        std::array<Rectangle<int16_t>, 2> views;
        Rectangle<int16_t> footer;
        Point<int16_t> last_cursor;
        uint64_t row_press = 0;
        bool stale = true;
    };
}
