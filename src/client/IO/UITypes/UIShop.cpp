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
#include "../Components/PanelControls.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/Packets/NpcInteractionPackets.h"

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

        bool rechargeable(int32_t id)
        {
            return id / 10000 == 207 || id / 10000 == 233;
        }
    }

    UIShop::UIShop(const CharLook&, const Inventory& in_inventory)
        : UIPanel("Shop"), inventory(in_inventory), mesolabel(Text::A11B, Text::LEFT, Text::WHITE)
    {
        buttons[SELL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Sell");
        buttons[RECHARGE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Recharge", PanelButton::SECONDARY);
        for (size_t i = 0; i < ITEM_TABS.size(); ++i)
            buttons[TAB0 + i] = std::make_unique<PanelButton>(PanelButton::TAB, ITEM_TAB_LABELS[i]);
        buttons[BUY0] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Buy", PanelButton::SECONDARY);
        change_tab(InventoryType::EQUIP);
        active = false;
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIShop::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto columns = panes({55, 45});
        views = {columns[0], columns[1]};
        const auto& left = views[0];
        const auto& right = views[1];

        merchant.set_action_width(static_cast<PanelButton&>(*buttons[BUY0]).natural_width());
        merchant.set_area(make_rect(left.l() + pad, left.r() - pad, left.t() + pad, left.b() - pad));
        place_buy_buttons();

        // Bag pane: the tab strip, the slot grid, and Sell and Recharge at the bottom right.
        const int strip = px(Constants::touch_first() ? TARGET : 40);
        std::vector<PanelButton*> tabs;
        for (size_t i = ITEM_TABS.size(); i-- > 0;)
            tabs.push_back(static_cast<PanelButton*>(buttons[TAB0 + i].get()));
        PanelButton::place_row(tabs, rel(make_rect(right.l(), right.r(), right.t(), right.t() + strip)), true);
        const int footer = right.b() - pad - target;
        owned.set_area(make_rect(right.l() + pad, right.r() - pad, right.t() + strip + pad, footer - gap));
        PanelButton::place_row({static_cast<PanelButton*>(buttons[SELL].get()),
            static_cast<PanelButton*>(buttons[RECHARGE].get())}, rel(make_rect(right.l() + pad, right.r() - pad, footer,
            footer + target)));
    }

    void UIShop::place_buy_buttons()
    {
        for (uint16_t row = 0; row < merchant.visible() || buttons.count(BUY0 + row); ++row)
        {
            auto& slot = buttons[BUY0 + row];
            if (!slot) slot = std::make_unique<PanelButton>(PanelButton::BUTTON, "Buy", PanelButton::SECONDARY);
            const auto area = merchant.action_bounds(merchant.first() + row);
            auto& button = static_cast<PanelButton&>(*slot);
            button.set_active(!area.empty());
            button.set_area(Rect(area.getlt() - position, area.getrb() - position));
        }
    }

    void UIShop::draw_content(float) const
    {
        const auto& right = views[1];
        UIStyle::draw_rounded(right, 0, UIStyle::CARD);
        const int strip = px(Constants::touch_first() ? TARGET : 40);
        UIStyle::draw_rounded(make_rect(right.l(), right.r(), right.t() + strip - 1, right.t() + strip), 0,
            UIStyle::DIVIDER);
        merchant.draw();
        owned.draw();

        const auto header = header_actions();
        const int chip = px(CHIP), width = chip_width(mesolabel, false), top = header.get_vertical().center() - chip / 2;
        draw_chip(make_rect(std::max<int>(header.l(), header.r() - px(PAD) - width), header.r() - px(PAD), top,
            top + chip), mesolabel, {}, true);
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
            std::vector<SlotGrid::Slot> slots;
            for (const auto& item : items)
                slots.push_back({ItemData::get(item.id).get_icon(false), tab == InventoryType::EQUIP ? 0 : item.count});
            owned.set_slots(slots);
            place_buy_buttons();
            refresh_actions();
        }

        const auto mesos = PanelList::mesos(inventory.get_meso());
        if (mesos != mesolabel.get_text())
            mesolabel.change_text(mesos);
    }

    void UIShop::refresh_actions()
    {
        static_cast<PanelButton&>(*buttons[SELL]).set_enabled(owned.selected() >= 0);
        buttons[RECHARGE]->set_active(can_recharge());
    }

    Button::State UIShop::button_pressed(uint16_t buttonid)
    {
        clear_tooltip();
        if (is_buy(buttonid))
        {
            merchant.select(static_cast<int>(merchant.first() + buttonid - BUY0));
            buy();
            return Button::NORMAL;
        }
        switch (buttonid)
        {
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
        if (merchant.cursor(cursorpos, pressed) || owned.cursor(cursorpos, pressed))
        {
            clear_tooltip();
            place_buy_buttons();
            return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        // Buy buttons sit on the cards and take the press first.
        for (const auto& [id, button] : buttons)
            if (is_buy(id) && button->is_active() && button->bounds(position).contains(cursorpos))
                return UIPanel::send_window_cursor(pressed, cursorpos);

        for (const bool merchant_side : {true, false})
        {
            const int index = merchant_side ? merchant.row_at(cursorpos) : owned.slot_at(cursorpos);
            if (index < 0) continue;
            if (!pressed)
            {
                show_item(index, merchant_side);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second click on the selection confirms on desktop; touch requires Buy or Sell.
                row_press = press;
                clear_tooltip();
                const bool again = index == (merchant_side ? merchant.selected() : owned.selected());
                if (merchant_side) merchant.select(index);
                else owned.select(index);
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
        place_buy_buttons();
    }

    void UIShop::rightclick(Point<int16_t> cursorpos)
    {
        if (Constants::touch_first()) return;

        const int slot = owned.slot_at(cursorpos);
        if (slot < 0) return;
        clear_tooltip();
        owned.select(slot);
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
            UI::get().emplace<UIEnterNumber>("How many would you like to buy?", onenter, 1, offer.buyable, 1, itemid,
                "Buy");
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
            UI::get().emplace<UIEnterNumber>("How many would you like to sell?", onenter, 1, item.count, 1, itemid,
                "Sell");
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
