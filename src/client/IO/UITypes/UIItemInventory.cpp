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
#include "UIPetIgnore.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/PanelList.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Character/CharStats.h"
#include "../../Character/Look/CharLook.h"
#include "../../Data/EquipData.h"
#include "../../Data/ItemData.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/FieldActions.h"
#include "../../Net/InventoryCommands.h"
#include "../../Net/MiniGame.h"
#include "../../Net/Pets.h"
#include "../../Net/PlayerShop.h"
#include "../../Net/Seating.h"
#include "../../Net/SpecialItems.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdlib>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double PAD = 8;
        constexpr double GAP = 6;
        constexpr double GRID_GAP = 5;
        constexpr double TARGET = 44;
        constexpr double CONTROL = 32;
        constexpr double STRIP = 36;
        constexpr double FOOTER = 36;
        constexpr double BAR = 4;
        constexpr double CHIP = 28;
        // The character column is at least this many slots wide.
        constexpr int PREVIEW_CELLS = 2;
        constexpr double FIGURE = 64;
        constexpr double LINE = 18;
        constexpr double POPUP_MARGIN = 12;
        // A press this close to where the popup opened, right after it, is the second click of a double click.
        constexpr double REPEAT_PRESS = 8;
        // Item icons are 32 UI pixels wide, so a slot never shrinks below this.
        constexpr int16_t MIN_CELL = 36;
        constexpr int16_t ICON = 32;
        constexpr int GRID_COLUMNS = 5;
        constexpr double TAB_GLYPH = 20;
        // Equip sword, Use potion, Setup chair, Etc box, Cash star.
        constexpr std::array<UIIcons::Glyph, ITEM_TABS.size()> TAB_GLYPHS{UIIcons::Glyph::SWORD,
            UIIcons::Glyph::POTION, UIIcons::Glyph::SIT, UIIcons::Glyph::BOX, UIIcons::Glyph::SKILLS};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Stacks ask how many to drop; single items drop at once.
        void drop_item(const Inventory& inventory, InventoryType::Id tab, int16_t slot)
        {
            const int32_t count = tab == InventoryType::EQUIP ? 1 : inventory.get_item_count(tab, slot);
            if (count <= 1)
            {
                inventory_commands::drop(tab, slot, 1);
                return;
            }
            UI::get().emplace<UIEnterNumber>("How many would you like to drop?",
                [tab, slot](int32_t quantity) { inventory_commands::drop(tab, slot, quantity); }, 1, count, 1);
        }

        // Scrolls (204) and projectiles (206, 207) are applied by dragging, not used directly.
        bool usable(int32_t item_id)
        {
            const int32_t prefix = item_id / 10000;
            return prefix != 204 && prefix != 206 && prefix != 207;
        }

        void set_text(Text& text, const std::string& value)
        {
            if (text.get_text() != value) text.change_text(value);
        }

        std::string count_text(int32_t count)
        {
            return count > 1 ? std::to_string(count) : "";
        }

        bool summoned(int32_t pet_id)
        {
            const auto& ids = pets::summoned();
            return pet_id && std::find(ids.begin(), ids.end(), pet_id) != ids.end();
        }

        // Whether an equipment item fits a worn slot: its own, or the same pet ability on any pet.
        bool fits(int32_t item_id, Equipslot::Id own, Equipslot::Id slot)
        {
            const auto ability = pets::slot_ability(slot);
            return own == slot || (ability != pets::Ability::NONE && EquipData::get(item_id).get_pet_ability() == ability);
        }
    }

    UIItemInventory::UIItemInventory(const Inventory& invent, const CharLook* char_look, const CharStats* char_stats)
        : UIPanel("Bag"), inventory(invent), look(char_look), stats(char_stats), equips(invent),
          mesos(Text::A12B, Text::LEFT, Text::WHITE), used(Text::A12B, Text::LEFT, Text::WHITE),
          name(Text::A13B, Text::LEFT, Text::WHITE), level(Text::A12B, Text::LEFT, Text::WHITE)
    {
        buttons[BT_GATHER] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Gather", PanelButton::SECONDARY);
        auto sort = std::make_unique<PanelButton>(PanelButton::ROUND);
        sort->set_glyph(UIIcons::Glyph::SORT);
        buttons[BT_SORT] = std::move(sort);
        auto close_item = std::make_unique<PanelButton>(PanelButton::GLYPH);
        close_item->set_glyph(UIIcons::Glyph::CLOSE);
        buttons[BT_CLOSE_ITEM] = std::move(close_item);
        buttons[BT_DROP] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Drop", PanelButton::SECONDARY);
        buttons[BT_ACTION] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Use");
        buttons[BT_PET_NEXT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Next", PanelButton::SECONDARY);
        buttons[BT_PET_IGNORE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Ignore");
        for (auto& line : pet_lines)
            line = Text(Text::A12M, Text::LEFT, Text::WHITE);
        for (uint16_t i = 0; i < TAB_COUNT; ++i)
        {
            // Tabs are glyphs; the button keeps the hit area and underline.
            buttons[BT_TAB + i] = std::make_unique<PanelButton>(PanelButton::TAB);
            counts[i] = Text(Text::A11M, Text::LEFT, Text::WHITE);
        }
        static_cast<PanelButton&>(*buttons[BT_TAB]).set_selected(true);
        sync_buttons();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    InventoryType::Id UIItemInventory::current_tab() const
    {
        return ITEM_TABS[tab];
    }

    void UIItemInventory::load_art()
    {
        projectile = Texture(nl::nx::ui["UIWindow2.img"]["Item"]["activeIcon"]);
    }

    void UIItemInventory::layout_content()
    {
        const auto split = panes({55, 45});
        left = split[0];
        right = split[1];
        const bool touch = Constants::touch_first();
        const int pad = px(PAD);

        // Right: the tab strip, five columns filling the width with the bar in the right padding, and the footer.
        strip = make_rect(right.l(), right.r(), right.t(), right.t() + px(touch ? TARGET : STRIP));
        for (uint16_t i = 0; i < TAB_COUNT; ++i)
            place_button(BT_TAB + i, make_rect(strip.l() + strip.width() * i / TAB_COUNT,
                strip.l() + strip.width() * (i + 1) / TAB_COUNT, strip.t(), strip.b()));
        footer = make_rect(right.l() + pad, right.r() - pad, right.b() - pad - px(touch ? TARGET : FOOTER),
            right.b() - pad);
        const auto grid = make_rect(right.l() + pad, right.r() - pad, strip.b() + pad, footer.t() - pad);

        // Left: the Equipment | Cash switch over two slot columns on each side of the character column, filling
        // the pane. Slots take the largest size that fits five rows, leaves the column two slots wide, and fits
        // five grid columns, so worn and bag slots match.
        const auto space = make_rect(left.l() + pad, left.r() - pad, left.t() + pad, left.b() - pad);
        const int equip_gap = px(GAP), control = px(touch ? TARGET : CONTROL), min_gap = px(GRID_GAP);
        layer.set_area(make_rect(space.l(), space.r(), space.t(), space.t() + control));
        const auto block = make_rect(space.l(), space.r(), space.t() + control + equip_gap, space.b());
        constexpr int COLUMNS = 2 * EquipInventoryLayout::COLUMNS;
        const int by_height = (block.height() + equip_gap) / EquipInventoryLayout::ROWS - equip_gap;
        const int by_width = (block.width() - COLUMNS * equip_gap) / (COLUMNS + PREVIEW_CELLS);
        const int by_grid = (grid.width() - (GRID_COLUMNS - 1) * min_gap) / GRID_COLUMNS;
        cell = static_cast<int16_t>(std::max<int>(MIN_CELL, std::min({by_height, by_width, by_grid})));
        equips.layout(block, cell, static_cast<int16_t>(equip_gap));
        // The Pet layer's Next and Ignore buttons stack at the bottom of the preview column.
        const auto& preview = equips.slots().get_preview();
        const int row = px(touch ? TARGET : CONTROL);
        place_button(BT_PET_NEXT, make_rect(preview.l(), preview.r(), preview.b() - 2 * row - equip_gap,
            preview.b() - row - equip_gap));
        place_button(BT_PET_IGNORE, make_rect(preview.l(), preview.r(), preview.b() - row, preview.b()));

        // The grid's gaps widen so its five columns still span the pane.
        cols = GRID_COLUMNS;
        gap = static_cast<int16_t>(std::max<int>(min_gap, (grid.width() - GRID_COLUMNS * cell) / (GRID_COLUMNS - 1)));
        const int pitch = cell + gap, bar_left = grid.r() + (pad - px(BAR)) / 2;
        rows = std::max<int>(1, (grid.height() + gap) / pitch);
        origin = grid.getlt();
        bar = make_rect(bar_left, bar_left + px(BAR), grid.t(), grid.t() + static_cast<int>(rows) * pitch - gap);
        scroll.set_extent((inventory.get_slotmax(current_tab()) + cols - 1) / cols, rows);
        scroll.set_area(bar);
        layout_footer();
        layout_popup();
    }

    void UIItemInventory::layout_footer()
    {
        // The used chip at the left with Sort after it; Gather at the right.
        const int sort_left = footer.l() + chip_width(used, true) + px(GAP);
        place_button(BT_SORT, make_rect(sort_left, sort_left + footer.height(), footer.t(), footer.b()));
        const int width = static_cast<PanelButton&>(*buttons.at(BT_GATHER)).natural_width();
        place_button(BT_GATHER, make_rect(footer.r() - width, footer.r(), footer.t(), footer.b()));
    }

    void UIItemInventory::layout_popup()
    {
        const auto bounds = body();
        const int margin = px(POPUP_MARGIN), middle = bounds.get_horizontal().center();
        card.set_area(make_rect(middle + margin / 2, bounds.r() - margin, bounds.t() + margin, bounds.b() - margin), true);
        compare.set_area(make_rect(bounds.l() + margin, middle - margin / 2, bounds.t() + margin, bounds.b() - margin),
            false);
        place_button(BT_CLOSE_ITEM, card.close_area());

        auto& drop_button = static_cast<PanelButton&>(*buttons.at(BT_DROP));
        auto& action_button = static_cast<PanelButton&>(*buttons.at(BT_ACTION));
        const auto row = card.action_area();
        const Rect relative(row.getlt() - position, row.getrb() - position);
        if (action == Action::NONE)
            PanelButton::place_row({&drop_button}, relative, true);
        else
            PanelButton::place_row({&action_button, &drop_button}, relative, true);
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

    Rectangle<int16_t> UIItemInventory::tab_glyph(size_t index) const
    {
        if (index >= TAB_COUNT) return {};
        const auto box = buttons.at(BT_TAB + index)->bounds(position);
        const int size = std::min<int>(px(TAB_GLYPH), box.height());
        const int group = size + px(GAP) / 2 + counts[index].width();
        const int left = std::max<int>(box.l(), box.l() + (box.width() - group) / 2);
        const int top = box.get_vertical().center() - size / 2;
        return make_rect(left, left + size, top, top + size);
    }

    Rectangle<int16_t> UIItemInventory::figure_area() const
    {
        const auto& preview = equips.slots().get_preview();
        if (preview.empty() || !stats) return preview;
        return make_rect(preview.l(), preview.r(), preview.t() + 2 * px(LINE) + px(GAP), preview.b());
    }

    Point<int16_t> UIItemInventory::icon_position(int16_t slot) const
    {
        return slot_bounds(slot).getlt() + Point<int16_t>((cell - ICON) / 2, (cell - ICON) / 2);
    }

    void UIItemInventory::draw_content(float) const
    {
        static const Texture no_icon;
        static const Text no_count;

        const auto header = header_actions();
        const int chip = px(CHIP), chip_top = header.get_vertical().center() - chip / 2;
        draw_chip(make_rect(header.r() - chip_width(mesos, false), header.r(), chip_top, chip_top + chip), mesos, {},
            true);

        // Left: the switch, then level and name above the character on its backdrop, between the equipped slots.
        layer.draw();
        if (layer.selected() == EquipInventoryLayout::PET)
            draw_pet();
        else if (const auto stage = figure_area(); !stage.empty())
        {
            const auto& preview = equips.slots().get_preview();
            const int line = px(LINE), inset = px(GAP), text_l = preview.l() + inset, text_r = preview.r() - inset;
            if (stats)
            {
                draw_text_in(level, make_rect(text_l, text_r, preview.t(), preview.t() + line), Text::LEFT,
                    UIStyle::ORANGE);
                draw_text_in(name, make_rect(text_l, text_r, preview.t() + line, preview.t() + 2 * line), Text::LEFT,
                    UIStyle::TEXT);
            }
            draw_backdrop(stage);
            // The character stands centred in the backdrop.
            const int feet = std::min<int>(stage.b() - inset, (stage.t() + stage.b() + px(FIGURE)) / 2);
            if (look)
                look->draw({stage.get_horizontal().center(), static_cast<int16_t>(feet)}, false, Stance::STAND1,
                    Expression::DEFAULT);
        }
        const bool hover = !Constants::touch_first();
        equips.draw(selected.tab == InventoryType::EQUIPPED ? selected.slot : 0,
            hover && hovered.tab == InventoryType::EQUIPPED ? hovered.slot : 0);

        // Right: the CARD pane, the strip baseline and tab glyphs, the grid, and the footer chip.
        UIStyle::draw_rounded(right, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(strip.l(), strip.r(), strip.b() - 1, strip.b()), 0, UIStyle::DIVIDER);
        for (uint16_t i = 0; i < TAB_COUNT; ++i)
        {
            const auto& button = *buttons.at(BT_TAB + i);
            const auto square = tab_glyph(i);
            if (!button.is_active() || square.empty()) continue;
            const bool lit = button.get_state() == Button::MOUSEOVER || button.get_state() == Button::PRESSED;
            UIIcons::draw_glyph_in(TAB_GLYPHS[i], square, i == tab ? UIStyle::ORANGE : lit ? UIStyle::TEXT :
                UIStyle::TEXT_MUTED);
            // The count sits after the glyph, level with its lower half.
            draw_text_in(counts[i], make_rect(square.r() + px(GAP) / 2, button.bounds(position).r(),
                square.get_vertical().center(), square.b()), Text::LEFT, UIStyle::TEXT_MUTED);
        }
        const auto type = current_tab();
        const int16_t slotmax = inventory.get_slotmax(type);
        const int16_t bulletslot = inventory.get_bulletslot();
        for (size_t row = 0; row < rows; ++row)
            for (size_t col = 0; col < cols; ++col)
            {
                const auto slot = static_cast<int16_t>((scroll.first() + row) * cols + col + 1);
                if (slot > slotmax) break;

                const auto box = slot_bounds(slot);
                const bool marked = (selected.tab == type && selected.slot == slot) || (newtab == type && newslot == slot);
                if (const auto item = items.find(slot); item != items.end())
                {
                    draw_slot(box, item->second.texture, item->second.count, marked);
                    if (hover && !marked && hovered == Selection{type, slot}) draw_hover(box);
                }
                else
                    draw_slot(box, no_icon, no_count, false);
                if (type == InventoryType::USE && slot == bulletslot)
                    projectile.draw({box.getlt()});
            }
        scroll.draw();
        const int used_top = footer.get_vertical().center() - chip / 2;
        draw_chip(make_rect(footer.l(), footer.l() + chip_width(used, true), used_top, used_top + chip), used,
            UIIcons::Glyph::INVENTORY);

        if (popup_open())
        {
            UIStyle::draw_rounded(Constants::screen_ui(), 0, UIStyle::BACKDROP);
            if (comparing()) compare.draw();
            card.draw();
        }
    }

    void UIItemInventory::update()
    {
        UIPanel::update();
        equips.update();
        if (stale)
        {
            stale = false;
            UI::get().cancel_drag();
            layout_content();
            load_icons();
        }
        if (counts_stale)
        {
            counts_stale = false;
            update_counts();
        }

        std::string amount = std::to_string(inventory.get_meso());
        string_format::split_number(amount);
        set_text(mesos, "Mesos " + amount);
        if (stats)
        {
            set_text(name, stats->get_name());
            set_text(level, "Lv. " + std::to_string(stats->get_stat(Maplestat::LEVEL)));
        }
        sync_pet();

        // The popup follows its slot: it closes when the item leaves and reloads when it changes.
        if (popup_open())
        {
            const int32_t id = inventory.get_item_id(selected.tab, selected.slot);
            if (!id)
                close_popup();
            else if (id != shown_id || count_of(selected) != shown_count)
                refresh_popup();
        }
    }

    void UIItemInventory::sync_pet()
    {
        const auto& ids = pets::summoned();
        const auto record = inventory.get_pet(inventory.find_pet(ids[pet]));
        const std::string pet_name = !record ? "No pet is out." : !record->name.empty() ? record->name :
            ItemData::get(record->item_id).get_name();
        set_text(pet_lines[0], pet_name);
        set_text(pet_lines[1], record ? "Lv. " + std::to_string(record->level) : "");
        set_text(pet_lines[2], record ? "Closeness " + std::to_string(record->closeness) : "");
        set_text(pet_lines[3], record ? "Fullness " + std::to_string(record->fullness) : "");
        const bool shown = layer.selected() == EquipInventoryLayout::PET && !popup_open();
        const auto out = std::count_if(ids.begin(), ids.end(), [](int32_t id) { return id != 0; });
        buttons.at(BT_PET_NEXT)->set_active(shown && out > 1);
        buttons.at(BT_PET_IGNORE)->set_active(shown && record &&
            pets::equipped(inventory, pet, pets::Ability::IGNORE_PICKUP));
    }

    void UIItemInventory::draw_pet() const
    {
        const auto& preview = equips.slots().get_preview();
        const int line = px(LINE), inset = px(GAP);
        for (size_t i = 0; i < pet_lines.size(); ++i)
        {
            const int top = preview.t() + static_cast<int>(i) * line;
            draw_text_in(pet_lines[i], make_rect(preview.l() + inset, preview.r() - inset, top, top + line), Text::LEFT,
                i == 0 ? UIStyle::TEXT : i == 1 ? UIStyle::ORANGE : UIStyle::TEXT_MUTED);
        }
    }

    void UIItemInventory::next_pet()
    {
        const auto& ids = pets::summoned();
        for (size_t step = 1; step < ids.size(); ++step)
            if (const size_t next = (pet + step) % ids.size(); ids[next])
            {
                pet = next;
                equips.set_layer(EquipInventoryLayout::PET, pet);
                return;
            }
    }

    void UIItemInventory::update_counts()
    {
        for (uint16_t i = 0; i < TAB_COUNT; ++i)
        {
            const auto type = ITEM_TABS[i];
            const int16_t slotmax = inventory.get_slotmax(type);
            int occupied = 0;
            for (int16_t slot = 1; slot <= slotmax; ++slot)
                if (inventory.get_item_id(type, slot)) ++occupied;
            set_text(counts[i], std::to_string(occupied));
            if (i == tab) set_text(used, std::to_string(occupied) + " / " + std::to_string(slotmax));
        }
        layout_footer();
    }

    void UIItemInventory::load_icons()
    {
        items.clear();
        const auto type = current_tab();
        const int16_t slotmax = inventory.get_slotmax(type);
        for (int16_t slot = 1; slot <= slotmax; ++slot)
            if (int32_t item_id = inventory.get_item_id(type, slot))
            {
                const Texture& texture = ItemData::get(item_id).get_icon(false);
                const int32_t count = type == InventoryType::EQUIP ? -1 : inventory.get_item_count(type, slot);
                items[slot] = {std::make_unique<Icon>(std::make_unique<ItemIcon>(type, inventory.find_equipslot(item_id),
                    slot, item_id, inventory), texture, count), texture, Text(Text::A11B, Text::LEFT, Text::WHITE,
                    count_text(count))};
            }
    }

    void UIItemInventory::show_tab(size_t index)
    {
        if (index >= TAB_COUNT || index == tab)
            return;
        static_cast<PanelButton&>(*buttons.at(BT_TAB + tab)).set_selected(false);
        tab = index;
        static_cast<PanelButton&>(*buttons.at(BT_TAB + tab)).set_selected(true);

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
        counts_stale = true;
        enable_gather();
    }

    Button::State UIItemInventory::button_pressed(uint16_t buttonid)
    {
        if (buttonid >= BT_TAB && buttonid < BT_TAB + TAB_COUNT)
        {
            show_tab(buttonid - BT_TAB);
            return Button::NORMAL;
        }
        switch (buttonid)
        {
        case BT_PET_NEXT:
            next_pet();
            break;
        case BT_PET_IGNORE:
            open_pet_ignore(pets::summoned()[pet]);
            break;
        case BT_GATHER:
            inventory_commands::gather(current_tab());
            break;
        case BT_SORT:
            inventory_commands::sort(current_tab());
            break;
        case BT_CLOSE_ITEM:
            close_popup();
            break;
        case BT_DROP:
        case BT_ACTION:
        {
            const Selection target = selected;
            const Action chosen = action;
            close_popup();
            if (buttonid == BT_DROP)
                drop(target);
            else
                run(chosen, target);
            break;
        }
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIItemInventory::open_popup(const Selection& slot, Point<int16_t> pos)
    {
        clear_tooltip();
        selected = slot;
        hovered = {};
        opened_press = UI::get().get_cursor_press_id();
        opened_at = pos;
        refresh_popup();
    }

    void UIItemInventory::refresh_popup()
    {
        const int32_t id = inventory.get_item_id(selected.tab, selected.slot);
        shown_id = id;
        shown_count = count_of(selected);
        card.set_item(id, shown_count, selected.tab == InventoryType::EQUIPPED ? "Equipped" : "");
        compare_id = selected.tab == InventoryType::EQUIP ?
            inventory.get_item_id(InventoryType::EQUIPPED, inventory.find_equipslot(id)) : 0;
        if (compare_id)
            compare.set_item(compare_id, 1, "Equipped");

        action = action_for(selected);
        const auto pet_record = inventory.get_pet(selected.slot);
        const bool out = selected.tab == InventoryType::CASH && pet_record && summoned(pet_record->pet_id);
        auto& button = static_cast<PanelButton&>(*buttons.at(BT_ACTION));
        button.set_label(action == Action::EQUIP ? "Equip" : action == Action::USE ? "Use" : action == Action::SIT ? "Sit" :
            action == Action::SET_UP_SHOP ? "Set up" : action == Action::PLAY ? "Play" :
            action == Action::SCROLL ? "Scroll" : action == Action::SUMMON ? (out ? "Dismiss" : "Summon") :
            action == Action::EFFECT ? "Effect" : "Unequip");
        button.set_enabled(action != Action::UNEQUIP || inventory.find_free_slot(InventoryType::EQUIP) > 0);
        layout_popup();
        sync_buttons();
    }

    // Also cancels a scroll waiting for its target.
    void UIItemInventory::close_popup()
    {
        scrolling = 0;
        selected = {};
        shown_id = 0;
        compare_id = 0;
        action = Action::NONE;
        sync_buttons();
    }

    void UIItemInventory::sync_buttons()
    {
        const bool open = popup_open();
        for (uint16_t i = 0; i < TAB_COUNT; ++i)
            buttons.at(BT_TAB + i)->set_active(!open);
        // Gather first; its response enables Sort until the tab changes.
        buttons.at(BT_GATHER)->set_active(!open);
        buttons.at(BT_SORT)->set_active(!open);
        static_cast<PanelButton&>(*buttons.at(BT_GATHER)).set_enabled(!sort_ready);
        static_cast<PanelButton&>(*buttons.at(BT_SORT)).set_enabled(sort_ready);
        buttons.at(BT_CLOSE_ITEM)->set_active(open);
        buttons.at(BT_DROP)->set_active(open);
        buttons.at(BT_ACTION)->set_active(open && action != Action::NONE);
        sync_pet();
    }

    UIItemInventory::Action UIItemInventory::action_for(const Selection& slot) const
    {
        switch (slot.tab)
        {
        case InventoryType::EQUIPPED:
            return Action::UNEQUIP;
        case InventoryType::EQUIP:
            return Action::EQUIP;
        case InventoryType::USE:
        {
            const int32_t item_id = inventory.get_item_id(slot.tab, slot.slot);
            if (special_items::scroll(item_id) && special_items::spirit())
                return Action::SCROLL;
            return usable(item_id) ? Action::USE : Action::NONE;
        }
        case InventoryType::SETUP:
            return seating::usable_chair(inventory.get_item_id(slot.tab, slot.slot)) ? Action::SIT : Action::NONE;
        case InventoryType::CASH:
        {
            const int32_t item_id = inventory.get_item_id(slot.tab, slot.slot);
            if (pets::is_pet(item_id))
                return Action::SUMMON;
            return player_shop::permit(item_id) ? Action::SET_UP_SHOP :
                field_actions::effect_item(item_id) ? Action::EFFECT : Action::NONE;
        }
        case InventoryType::ETC:
            return mini_game::playable(inventory.get_item_id(slot.tab, slot.slot)) ? Action::PLAY : Action::NONE;
        default:
            return Action::NONE;
        }
    }

    void UIItemInventory::run(Action chosen, const Selection& slot)
    {
        const int32_t item_id = inventory.get_item_id(slot.tab, slot.slot);
        if (!item_id)
            return;
        switch (chosen)
        {
        case Action::EQUIP:
            Stage::get().get_player().equip_item(slot.slot, inventory.find_equipslot(item_id));
            break;
        case Action::USE:
            inventory_commands::use(slot.slot, item_id);
            break;
        case Action::SIT:
            seating::chair(item_id);
            break;
        case Action::SET_UP_SHOP:
            player_shop::start(item_id);
            break;
        case Action::PLAY:
            mini_game::play(item_id);
            break;
        case Action::SUMMON:
            pets::toggle(slot.slot, item_id);
            break;
        case Action::EFFECT:
            field_actions::toggle_item_effect(item_id);
            break;
        case Action::SCROLL:
            show_tab(0);
            scrolling = slot.slot;
            special_items::ask_target();
            break;
        case Action::UNEQUIP:
            if (int16_t freeslot = inventory.find_free_slot(InventoryType::EQUIP))
                inventory_commands::unequip(slot.slot, freeslot);
            break;
        case Action::NONE:
            break;
        }
    }

    void UIItemInventory::drop(const Selection& slot)
    {
        if (!inventory.get_item_id(slot.tab, slot.slot))
            return;
        if (slot.tab == InventoryType::EQUIPPED)
            inventory_commands::unequip(slot.slot, 0);
        else
            drop_item(inventory, slot.tab, slot.slot);
    }

    UIItemInventory::Selection UIItemInventory::selection_at(Point<int16_t> pos) const
    {
        if (const int16_t slot = slot_at(pos); get_icon(slot))
            return {current_tab(), slot};
        if (const auto* worn = equips.slots().slot_at(pos); worn && equips.icon(worn->equip_slot))
            return {InventoryType::EQUIPPED, worn->inventory_slot};
        return {};
    }

    int32_t UIItemInventory::count_of(const Selection& slot) const
    {
        return slot.tab == InventoryType::EQUIP || slot.tab == InventoryType::EQUIPPED ? 1 :
            inventory.get_item_count(slot.tab, slot.slot);
    }

    void UIItemInventory::doubleclick(Point<int16_t> cursorpos)
    {
        const Selection target = selection_at(cursorpos);
        if (target.tab == InventoryType::NONE || (popup_open() && !(target == selected)))
            return;
        close_popup();
        run(action_for(target), target);
    }

    void UIItemInventory::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        if (popup_open())
            return;

        // An icon released over its own slot is a click: it opens the popup.
        if (const int16_t slot = slot_at(cursorpos))
        {
            const auto tab_type = current_tab();
            const int32_t item_id = inventory.get_item_id(tab_type, slot);
            if (item_id && &icon == get_icon(slot))
            {
                open_popup({tab_type, slot}, cursorpos);
                return;
            }
            const bool equip = item_id && tab_type == InventoryType::EQUIP;
            icon.drop_on_items(tab_type, equip ? inventory.find_equipslot(item_id) : Equipslot::NONE, slot, equip);
        }
        else if (const auto* worn = equips.slots().slot_at(cursorpos))
        {
            if (&icon == equips.icon(worn->equip_slot))
                open_popup({InventoryType::EQUIPPED, worn->inventory_slot}, cursorpos);
            else
                icon.drop_on_equips(worn->equip_slot);
        }
    }

    UIElement::CursorResult UIItemInventory::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (popup_open())
        {
            // The second press of a double click lands where the first opened the popup; leave it to doubleclick.
            const uint64_t press = UI::get().get_cursor_press_id();
            if (pressed && press == opened_press + 1 && std::abs(cursorpos.x() - opened_at.x()) <= px(REPEAT_PRESS) &&
                std::abs(cursorpos.y() - opened_at.y()) <= px(REPEAT_PRESS))
                return {Cursor::CLICKING, true};
            // Only the popup's buttons are active; the frame's Close and tabs sit under the dimmed backdrop.
            if (CursorResult result = UIWindow::send_window_cursor(pressed, cursorpos))
                return result;
            const bool inside = card.bounds().contains(cursorpos) || (comparing() && compare.bounds().contains(cursorpos));
            if (pressed && !inside)
                close_popup();
            return {pressed ? Cursor::CLICKING : Cursor::IDLE, true};
        }

        // A waiting scroll goes to the equipment pressed next; any other press cancels it.
        if (scrolling && pressed)
        {
            const Selection target = selection_at(cursorpos);
            if (target.tab == InventoryType::EQUIP || target.tab == InventoryType::EQUIPPED)
                special_items::enhance(scrolling, target.tab, target.slot);
            scrolling = 0;
            return {Cursor::CLICKING, true};
        }

        hovered = {};
        if (scroll.cursor(cursorpos, pressed))
        {
            clear_tooltip();
            return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        if (const int segment = layer.segment_at(cursorpos); segment >= 0)
        {
            clear_tooltip();
            if (pressed) switch_layer(static_cast<size_t>(segment));
            return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }

        // Touch taps need a clickable cursor to reach the slot; a drag then scrolls the grid.
        const auto grabbable = Constants::touch_first() ? Cursor::CANCLICK : Cursor::CANGRAB;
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
            hovered = {current_tab(), slot};
            show_item(slot);
            return {grabbable, true};
        }
        if (const auto* worn = equips.slots().slot_at(cursorpos))
            if (Icon* icon = equips.icon(worn->equip_slot))
            {
                if (pressed)
                {
                    icon->start_drag(cursorpos - worn->icon_position());
                    UI::get().drag_icon(icon);
                    clear_tooltip();
                    return {Cursor::GRABBING, true};
                }
                hovered = {InventoryType::EQUIPPED, worn->inventory_slot};
                UI::get().show_equip(Tooltip::EQUIPINVENTORY, worn->inventory_slot);
                return {grabbable, true};
            }

        clear_tooltip();
        return UIPanel::send_window_cursor(pressed, cursorpos);
    }

    bool UIItemInventory::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        hovered = {};
        if (scroll.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIItemInventory::switch_layer(size_t index)
    {
        if (index == layer.selected()) return;
        layer.select(index);
        equips.set_layer(static_cast<EquipInventoryLayout::Layer>(index), pet);
        sync_pet();
    }

    void UIItemInventory::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if ((popup_open() || scrolling) && pressed && escape)
            close_popup();
        else
            UIPanel::send_key(keycode, pressed, escape);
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
                if (auto item = items.find(slot); item != items.end())
                {
                    item->second.icon->set_count(arg);
                    item->second.count.change_text(count_text(arg));
                }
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
        if (mode == Inventory::ADD || mode == Inventory::REMOVE)
            counts_stale = true;
    }

    void UIItemInventory::enable_sort()
    {
        sort_ready = true;
        sync_buttons();
        buttons[BT_SORT]->set_state(Button::NORMAL);
    }

    void UIItemInventory::enable_gather()
    {
        sort_ready = false;
        sync_buttons();
        buttons[BT_GATHER]->set_state(Button::NORMAL);
    }

    void UIItemInventory::toggle_active()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        close_popup();
        UIPanel::toggle_active();
    }

    void UIItemInventory::close()
    {
        UI::get().cancel_drag();
        clear_tooltip();
        close_popup();
        UIPanel::close();
    }

    void UIItemInventory::send_scroll(double yoffset)
    {
        if (popup_open())
            return;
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
        UI::get().clear_tooltip(Tooltip::EQUIPINVENTORY);
    }

    Icon* UIItemInventory::get_icon(int16_t slot) const
    {
        const auto item = items.find(slot);
        return item != items.end() ? item->second.icon.get() : nullptr;
    }

    UIItemInventory::ItemIcon::ItemIcon(InventoryType::Id st, Equipslot::Id eqs, int16_t s, int32_t id,
        const Inventory& invent) : sourcetab(st), eqsource(eqs), source(s), item_id(id), inventory(invent) {}

    void UIItemInventory::ItemIcon::drop_on_stage() const
    {
        drop_item(inventory, sourcetab, source);
    }

    void UIItemInventory::ItemIcon::drop_on_equips(Equipslot::Id eqslot) const
    {
        switch (sourcetab)
        {
        case InventoryType::EQUIP:
            if (fits(item_id, eqsource, eqslot))
            {
                Stage::get().get_player().equip_item(source, eqslot);
            }
            break;
        case InventoryType::USE:
            inventory_commands::scroll(source, eqslot);
            break;
        default:
            break;
        }
    }

    void UIItemInventory::ItemIcon::drop_on_items(InventoryType::Id tab, Equipslot::Id, int16_t slot, bool) const
    {
        if (tab != sourcetab || slot == source)
            return;

        inventory_commands::move(tab, source, slot);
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
