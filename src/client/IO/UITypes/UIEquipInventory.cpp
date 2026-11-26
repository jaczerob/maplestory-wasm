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

#include "UIStatsInfo.h"

#include "../UI.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Character/Look/CharLook.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/InventoryPackets.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double CELL = 40;
        constexpr double GAP = 4;
        constexpr double TARGET = 44;
        constexpr double CASH_WIDTH = 96;
        constexpr double FOOTER_GAP = 8;
        // Item icons are 32 UI pixels wide, so a slot never shrinks below this.
        constexpr int16_t MIN_CELL = 36;

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    UIEquipInventory::UIEquipInventory(const Inventory& invent, const CharLook* char_look)
        : UIPanel("Character", UIStatsinfo::TABS), inventory(invent), look(char_look)
    {
        buttons[BT_CASH] = std::make_unique<PanelButton>(PanelButton::TAB, "Cash");
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIEquipInventory::layout_content()
    {
        const auto area = content();
        const int16_t target = px(TARGET);
        const Rectangle<int16_t> footer(static_cast<int16_t>(area.r() - px(CASH_WIDTH)), area.r(),
            static_cast<int16_t>(area.b() - target), area.b());
        const Rectangle<int16_t> grid(area.l(), area.r(), area.t(),
            static_cast<int16_t>(std::max<int>(area.t(), footer.t() - px(FOOTER_GAP))));
        static_cast<PanelButton&>(*buttons.at(BT_CASH)).set_area({footer.getlt() - position, footer.getrb() - position});
        layout = EquipInventoryLayout(grid, std::max(px(CELL), MIN_CELL), px(GAP), cash);

        labels.clear();
        for (const auto& slot : layout.get_slots())
            labels.emplace_back(Text::A11M, Text::CENTER, Text::LIGHTGREY, slot.label);
    }

    void UIEquipInventory::draw_content(float alpha) const
    {
        if (const auto& preview = layout.get_preview(); !preview.empty())
        {
            UIStyle::draw_panel(preview, UIStyle::PANEL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
            if (look)
                look->draw({preview.get_horizontal().center(),
                    static_cast<int16_t>(preview.b() - preview.height() / 6)}, false, Stance::STAND1, Expression::DEFAULT);
        }

        const auto& slots = layout.get_slots();
        for (size_t i = 0; i < slots.size(); ++i)
        {
            const auto& slot = slots[i];
            UIStyle::draw_panel(slot.bounds, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::PANEL_BORDER);
            if (const auto& icon = icons[slot.equip_slot])
                icon->draw(slot.icon_position());
            else
                labels[i].draw({slot.bounds.get_horizontal().center(),
                    static_cast<int16_t>(slot.bounds.get_vertical().center() - labels[i].height() / 2)});
        }
    }

    void UIEquipInventory::update()
    {
        UIPanel::update();
        if (stale)
        {
            stale = false;
            UI::get().cancel_drag();
            load_icons();
        }
    }

    Button::State UIEquipInventory::button_pressed(uint16_t id)
    {
        if (id == BT_CASH)
        {
            // Release the icon before replacing its owning slot objects.
            UI::get().cancel_drag();
            cash = !cash;
            static_cast<PanelButton&>(*buttons.at(BT_CASH)).set_selected(cash);
            layout_content();
            load_icons();
        }
        return Button::NORMAL;
    }

    void UIEquipInventory::tab_changed(size_t tab)
    {
        if (tab == 0) return;
        UI::get().send_menu(KeyAction::CHARSTATS);
        select_tab(0);
    }

    void UIEquipInventory::load_icons()
    {
        icons.clear();
        for (const auto& slot : layout.get_slots())
            if (int32_t item_id = inventory.get_item_id(InventoryType::EQUIPPED, slot.inventory_slot))
                icons[slot.equip_slot] = std::make_unique<Icon>(
                    std::make_unique<EquipIcon>(slot.inventory_slot, inventory),
                    ItemData::get(item_id).get_icon(false), -1);
        clear_tooltip();
    }

    UIElement::CursorResult UIEquipInventory::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (const auto* slot = layout.slot_at(cursorpos))
        {
            if (auto* icon = icons[slot->equip_slot].get())
            {
                if (pressed)
                {
                    icon->start_drag(cursorpos - slot->icon_position());
                    UI::get().drag_icon(icon);
                    clear_tooltip();
                    return {Cursor::GRABBING, true};
                }
                UI::get().show_equip(Tooltip::EQUIPINVENTORY, slot->inventory_slot);
                return {Cursor::CANGRAB, true};
            }
        }
        clear_tooltip();
        return UIPanel::send_window_cursor(pressed, cursorpos);
    }

    void UIEquipInventory::doubleclick(Point<int16_t> cursorpos)
    {
        if (const auto* slot = layout.slot_at(cursorpos))
            if (icons[slot->equip_slot])
                if (int16_t freeslot = inventory.find_free_slot(InventoryType::EQUIP))
                    UnequipItemPacket(slot->inventory_slot, freeslot).dispatch();
    }

    void UIEquipInventory::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        if (const auto* slot = layout.slot_at(cursorpos))
            icon.drop_on_equips(slot->equip_slot);
    }

    void UIEquipInventory::toggle_active()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        UIPanel::toggle_active();
    }

    void UIEquipInventory::close()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        UIPanel::close();
    }

    void UIEquipInventory::modify(int16_t, int8_t mode, int16_t)
    {
        // Moves can replace both a normal and a cash slot in one response, so
        // the committed inventory is read again on the next update.
        if (mode == Inventory::ADD || mode == Inventory::SWAP || mode == Inventory::REMOVE)
            stale = true;
    }

    void UIEquipInventory::clear_tooltip()
    {
        UI::get().clear_tooltip(Tooltip::EQUIPINVENTORY);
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
