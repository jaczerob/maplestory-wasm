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
#include "UIShop.h"
#include "UINotice.h"

#include "../UI.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/Packets/NpcInteractionPackets.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double MIN_VIEW = 220;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        bool rechargeable(int32_t id)
        {
            return id / 10000 == 207 || id / 10000 == 233;
        }
    }

    UIShop::UIShop(const CharLook&, const Inventory& in_inventory)
        : UIPanel("Shop"), inventory(in_inventory), mesolabel(Text::A11M, Text::LEFT, Text::SLATE),
          merchant_title(Text::A12M, Text::LEFT, Text::SLATE, "Merchant")
    {
        buttons[BUY] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Buy");
        buttons[SELL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Sell");
        buttons[RECHARGE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Recharge");
        for (size_t i = 0; i < ITEM_TABS.size(); ++i)
            buttons[TAB0 + i] = std::make_unique<PanelButton>(PanelButton::TAB, ITEM_TAB_LABELS[i]);
        change_tab(InventoryType::EQUIP);
        active = false;
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIShop::layout_content()
    {
        const int16_t target = px(TARGET), gap = px(GAP);
        const auto rel = [this](int l, int r, int t, int b) {
            return Rectangle<int16_t>(static_cast<int16_t>(l - position.x()), static_cast<int16_t>(r - position.x()),
                static_cast<int16_t>(t - position.y()), static_cast<int16_t>(b - position.y()));
        };
        views = paired_content(px(MIN_VIEW));
        const auto& left = views[0];
        const auto& right = views[1];

        merchant.set_area({left.l(), left.r(), static_cast<int16_t>(left.t() + target + gap),
            static_cast<int16_t>(left.b() - target - gap)});
        footer = {left.l(), left.r(), static_cast<int16_t>(left.b() - target), left.b()};
        PanelButton::place_row({static_cast<PanelButton*>(buttons[BUY].get())},
            rel(footer.l(), footer.r(), footer.t(), footer.b()));

        std::vector<PanelButton*> tabs;
        for (size_t i = ITEM_TABS.size(); i-- > 0;)
            tabs.push_back(static_cast<PanelButton*>(buttons[TAB0 + i].get()));
        PanelButton::place_row(tabs, rel(right.l(), right.r(), right.t(), right.t() + target), true);
        owned.set_area({right.l(), right.r(), static_cast<int16_t>(right.t() + target + gap),
            static_cast<int16_t>(right.b() - target - gap)});
        PanelButton::place_row({static_cast<PanelButton*>(buttons[SELL].get()),
            static_cast<PanelButton*>(buttons[RECHARGE].get())}, rel(right.l(), right.r(), right.b() - target, right.b()));
    }

    void UIShop::draw_content(float) const
    {
        const auto& left = views[0];
        merchant_title.draw({left.l(), static_cast<int16_t>(left.t() + (px(TARGET) - merchant_title.height()) / 2)});
        merchant.draw();
        owned.draw();
        mesolabel.draw({footer.l(), static_cast<int16_t>(footer.get_vertical().center() - mesolabel.height() / 2)});
    }

    void UIShop::update()
    {
        UIPanel::update();
        if (stale)
        {
            stale = false;
            std::vector<PanelList::Row> rows;
            for (const auto& offer : offers)
                rows.push_back(PanelList::item(offer.id, 0, PanelList::mesos(offer.price)));
            merchant.set_rows(rows);
            rows.clear();
            for (const auto& item : items)
                rows.push_back(PanelList::item(item.id, tab == InventoryType::EQUIP ? 0 : item.count,
                    PanelList::mesos(ItemData::get(item.id).get_price())));
            owned.set_rows(rows);
            refresh_actions();
        }

        const auto mesos = PanelList::mesos(inventory.get_meso());
        if (mesos != mesolabel.get_text())
            mesolabel.change_text(mesos);
    }

    void UIShop::refresh_actions()
    {
        static_cast<PanelButton&>(*buttons[BUY]).set_enabled(merchant.selected() >= 0);
        static_cast<PanelButton&>(*buttons[SELL]).set_enabled(owned.selected() >= 0);
        buttons[RECHARGE]->set_active(can_recharge());
    }

    Button::State UIShop::button_pressed(uint16_t buttonid)
    {
        clear_tooltip();
        switch (buttonid)
        {
        case BUY:
            buy();
            return merchant.selected() >= 0 ? Button::NORMAL : Button::DISABLED;
        case SELL:
            sell();
            return owned.selected() >= 0 ? Button::NORMAL : Button::DISABLED;
        case RECHARGE:
            recharge();
            return Button::NORMAL;
        default:
            if (buttonid >= TAB0 && buttonid < TAB0 + ITEM_TABS.size())
                change_tab(ITEM_TABS[buttonid - TAB0]);
            return Button::NORMAL;
        }
    }

    UIElement::CursorResult UIShop::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        for (auto* list : {&merchant, &owned})
            if (list->cursor(cursorpos, pressed))
            {
                clear_tooltip();
                return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }

        for (const bool merchant_side : {true, false})
        {
            auto& list = merchant_side ? merchant : owned;
            const int row = list.row_at(cursorpos);
            if (row < 0) continue;
            if (!pressed)
            {
                show_item(row, merchant_side);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second click on the selection confirms on desktop; touch requires Buy or Sell.
                row_press = press;
                clear_tooltip();
                const bool again = row == list.selected();
                list.select(row);
                refresh_actions();
                if (again && !Constants::touch_first())
                    merchant_side ? buy() : sell();
            }
            return {Cursor::CLICKING, true};
        }

        clear_tooltip();
        return UIPanel::send_window_cursor(pressed, cursorpos);
    }

    bool UIShop::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (merchant.cursor(cursorpos, down) || owned.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIShop::send_scroll(double yoffset)
    {
        clear_tooltip();
        if (views[0].contains(last_cursor))
            merchant.scroll_wheel(yoffset);
        else if (views[1].contains(last_cursor))
            owned.scroll_wheel(yoffset);
    }

    void UIShop::rightclick(Point<int16_t> cursorpos)
    {
        if (Constants::touch_first()) return;

        const int row = owned.row_at(cursorpos);
        if (row < 0) return;
        clear_tooltip();
        owned.select(row);
        refresh_actions();
        sell();
    }

    void UIShop::close()
    {
        clear_tooltip();
        UIPanel::close();
        NpcShopActionPacket().dispatch();
    }

    void UIShop::clear_tooltip()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
    }

    void UIShop::show_item(int index, bool merchant_side)
    {
        if (merchant_side && index < static_cast<int>(offers.size()))
            UI::get().show_item(Tooltip::SHOP, offers[index].id);
        else if (!merchant_side && index < static_cast<int>(items.size()))
        {
            if (tab == InventoryType::EQUIP)
                UI::get().show_equip(Tooltip::SHOP, items[index].slot);
            else
                UI::get().show_item(Tooltip::SHOP, items[index].id);
        }
    }

    void UIShop::change_tab(InventoryType::Id type)
    {
        tab = type;
        for (size_t i = 0; i < ITEM_TABS.size(); ++i)
            static_cast<PanelButton&>(*buttons[TAB0 + i]).set_selected(ITEM_TABS[i] == tab);
        items = inventory_items(inventory, tab);
        owned.reset();
        stale = true;
        refresh_actions();
    }

#ifdef JOURNEY_HEADLESS_BOT
    std::vector<int32_t> UIShop::bot_stock() const
    {
        std::vector<int32_t> stock;
        for (const auto& offer : offers)
            stock.push_back(offer.id);
        return stock;
    }

    bool UIShop::bot_buy(int32_t id)
    {
        for (size_t index = 0; index < offers.size(); ++index)
        {
            if (offers[index].id != id)
                continue;
            merchant.select(static_cast<int>(index));
            buy();
            return true;
        }
        return false;
    }

    bool UIShop::bot_sell(int32_t id)
    {
        const auto type = InventoryType::by_item_id(id);
        if (type == InventoryType::NONE || !inventory.find_item(type, id))
            return false;
        change_tab(type);
        for (size_t index = 0; index < items.size(); ++index)
        {
            if (items[index].id != id)
                continue;
            owned.select(static_cast<int>(index));
            sell();
            return true;
        }
        return false;
    }
#endif

    void UIShop::reset(int32_t)
    {
        offers.clear();
        merchant.reset();
        change_tab(InventoryType::EQUIP);
        open();
    }

    void UIShop::modify(InventoryType::Id type)
    {
        if (type == tab)
            change_tab(type);
    }

    void UIShop::add_item(int32_t id, int32_t price, int32_t pitch, int32_t time, int16_t buyable)
    {
        add_rechargable(id, price, pitch, time, 0, buyable);
    }

    void UIShop::add_rechargable(int32_t id, int32_t price, int32_t, int32_t, int16_t, int16_t buyable)
    {
        offers.push_back({id, price, buyable});
        stale = true;
    }

    void UIShop::buy() const
    {
        const int selection = merchant.selected();
        if (selection < 0 || selection >= static_cast<int>(offers.size()))
            return;

        const Offer& offer = offers[selection];
        const auto slot = static_cast<int16_t>(selection);
        const int32_t itemid = offer.id;
        if (offer.buyable > 1)
        {
            auto onenter = [slot, itemid](int32_t qty) {
                NpcShopActionPacket(slot, itemid, qty, true).dispatch();
            };
            UI::get().emplace<UIEnterNumber>("How many would you like to buy?", onenter, 1, offer.buyable, 1);
        }
        else if (offer.buyable > 0)
        {
            auto ondecide = [slot, itemid](bool yes) {
                if (yes)
                    NpcShopActionPacket(slot, itemid, 1, true).dispatch();
            };
            UI::get().emplace<UIYesNo>("Would you like to buy the item?", ondecide);
        }
    }

    void UIShop::sell() const
    {
        const int selection = owned.selected();
        if (selection < 0 || selection >= static_cast<int>(items.size()))
            return;

        const InventoryItem& item = items[selection];
        const int32_t itemid = item.id;
        const int16_t slot = item.slot;
        if (item.count > 1)
        {
            auto onenter = [itemid, slot](int32_t qty) {
                NpcShopActionPacket(slot, itemid, qty, false).dispatch();
            };
            UI::get().emplace<UIEnterNumber>("How many would you like to sell?", onenter, 1, item.count, 1);
        }
        else if (item.count > 0)
        {
            auto ondecide = [itemid, slot](bool yes) {
                if (yes)
                    NpcShopActionPacket(slot, itemid, 1, false).dispatch();
            };
            UI::get().emplace<UIYesNo>("Would you like to sell the item?", ondecide);
        }
    }

    bool UIShop::can_recharge() const
    {
        const int selection = owned.selected();
        return tab == InventoryType::USE && selection >= 0 && selection < static_cast<int>(items.size()) &&
            rechargeable(items[selection].id);
    }

    void UIShop::recharge() const
    {
        if (can_recharge())
            NpcShopActionPacket(items[owned.selected()].slot).dispatch();
    }
}
