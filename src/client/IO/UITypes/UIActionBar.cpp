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
#include "UIActionBar.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        constexpr int FLASH_TICKS = 150 / Constants::TIMESTEP;
        constexpr Color FLASH{0x4FD6F066u};
        constexpr int16_t BADGE_HEIGHT = 12;

        Point<int16_t> center(const Rect& area)
        {
            return {area.get_horizontal().center(), area.get_vertical().center()};
        }

        // Round backdrop under a paging button.
        void draw_round(const Rect& area)
        {
            UIStyle::draw_circle(area, UIStyle::PANEL);
            UIStyle::draw_ring(area, UIStyle::BORDER, UIStyle::PANEL_BORDER);
        }
    }

    UIActionBar::UIActionBar(const Keyboard& keyboard, const Inventory* inventory,
        QuickslotModel::Cooldown cooldown, const Skillbook* in_skills)
        : UIElement({}, {}), quickslots(keyboard, inventory, std::move(cooldown)), skills(in_skills)
    {
        const nl::node paging = nl::nx::ui["UIWindow2.img"]["UtilDlgEx"];
        buttons[BT_PREV] = std::make_unique<MapleButton>(paging["BtPrev"]);
        buttons[BT_NEXT] = std::make_unique<MapleButton>(paging["BtNext"]);
        for (int key = 1; key < 256; ++key)
        {
            if (!Keyboard::is_bindable_key(static_cast<uint8_t>(key))) continue;
            const std::string name = Keyboard::display_name(static_cast<uint8_t>(key));
            if (!name.empty())
                key_labels.emplace(static_cast<uint8_t>(key), Text(Text::A11M, Text::CENTER, Text::WHITE, name));
        }
        update_layout();
    }

    void UIActionBar::draw(float alpha) const
    {
        if (Constants::touch_first()) return;
        for (size_t cell = 0; cell < cells.size(); ++cell)
            if (cells[cell].width() > 0) draw_cell(cells[cell], pages.slot_at(cell));

        if (pages.paged())
        {
            const auto layout = UnifiedHudLayout::current();
            draw_round(layout.action_prev);
            draw_round(layout.action_next);
            Text indicator(Text::A11M, Text::CENTER, Text::WHITE,
                std::to_string(pages.page() + 1) + "/" + std::to_string(pages.page_count()));
            indicator.draw({layout.action_next.get_horizontal().center(),
                static_cast<int16_t>(layout.action_next.t() - indicator.height())});
        }
        draw_buttons(alpha);
    }

    void UIActionBar::draw_cell(const Rect& area, int slot) const
    {
        const bool hovered = slot >= 0 && slot == hover;
        UIStyle::draw_panel(area, UIStyle::CELL_RADIUS, hovered ? UIStyle::BUTTON_HOVER : UIStyle::CELL,
            hovered ? UIStyle::ACCENT : UIStyle::PANEL_BORDER);
        if (slot < 0) return;

        const bool bound = quickslots.mapping(slot).type != KeyType::NONE;
        const Point<int16_t> icon_position(static_cast<int16_t>(area.l() + (area.width() - 32) / 2),
            static_cast<int16_t>(area.t() + (area.height() - 32) / 2));
        if (const auto* icon = quickslots.icon(slot)) icon->draw(icon_position);

        if (const auto remaining = quickslots.cooldown(slot); remaining > 0)
        {
            UIStyle::draw_cooldown(area, quickslots.cooldown_fraction(slot), UIStyle::COOLDOWN);
            Text seconds(Text::A12B, Text::CENTER, Text::WHITE, std::to_string(remaining));
            seconds.draw(center(area) - Point<int16_t>(0, seconds.height() / 2));
        }
        else if (bound && !quickslots.usable(slot))
            UIStyle::draw_panel(area, UIStyle::CELL_RADIUS, UIStyle::COOLDOWN, Color());

        if (flash_ticks > 0 && quickslots.key(slot) == flash_key)
            UIStyle::draw_panel(area, UIStyle::CELL_RADIUS, FLASH, UIStyle::ACCENT);

        if (const auto count = quickslots.count(slot); count >= 0)
        {
            Text label(Text::A11M, Text::RIGHT, Text::WHITE, std::to_string(count));
            label.draw({static_cast<int16_t>(area.r() - 3), static_cast<int16_t>(area.b() - label.height() - 1)});
        }
        if (const auto name = key_labels.find(quickslots.key(slot)); name != key_labels.end())
        {
            const auto width = static_cast<int16_t>(name->second.width() + 4);
            const Rect badge(area.l() + 2, area.l() + 2 + width, area.t() + 2, area.t() + 2 + BADGE_HEIGHT);
            UIStyle::draw_panel(badge, 3, UIStyle::PANEL, Color());
            name->second.draw({badge.get_horizontal().center(), badge.t()});
        }
    }

    void UIActionBar::update()
    {
        UIElement::update();
        update_layout();
        if (flash_ticks > 0) --flash_ticks;
    }

    void UIActionBar::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIActionBar::is_in_range(Point<int16_t> cursorpos) const
    {
        if (Constants::touch_first()) return false;
        if (std::any_of(cells.begin(), cells.end(), [cursorpos](const auto& cell) { return cell.contains(cursorpos); }))
            return true;
        for (const auto& [_, button] : buttons)
            if (button->is_active() && button->bounds(position).contains(cursorpos)) return true;
        return false;
    }

    UIElement::CursorResult UIActionBar::send_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        const int slot = slot_at(cursorpos);
        set_hover(slot);
        if (CursorResult result = UIElement::send_cursor(pressed, cursorpos)) return result;
        if (slot < 0) return {Cursor::IDLE, is_in_range(cursorpos)};
        const auto press = UI::get().get_cursor_press_id();
        if (pressed && press != last_press)
        {
            last_press = press;
            quickslots.activate(slot, [](KeyType::Id type, int32_t action, bool down) {
                return UI::get().send_action(type, action, down);
            });
        }
        return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIActionBar::remove_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        set_hover(NO_HOVER);
        return UIElement::remove_cursor(clicked, cursorpos);
    }

    void UIActionBar::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        if (const int slot = slot_at(cursorpos); slot >= 0 && quickslots.bind(slot, icon.get_key_mapping()))
            set_hover(NO_HOVER);
    }

    void UIActionBar::flash(uint8_t key)
    {
        if (Constants::touch_first()) return;
        flash_key = key;
        flash_ticks = FLASH_TICKS;
    }

    UIElement::Type UIActionBar::get_type() const
    {
        return TYPE;
    }

    int UIActionBar::slot_at(Point<int16_t> cursorpos) const
    {
        if (Constants::touch_first()) return -1;
        for (size_t cell = 0; cell < cells.size(); ++cell)
            if (cells[cell].contains(cursorpos)) return pages.slot_at(cell);
        return -1;
    }

    Button::State UIActionBar::button_pressed(uint16_t id)
    {
        pages.step(quickslots, id == BT_PREV ? -1 : 1);
        return Button::NORMAL;
    }

    void UIActionBar::set_hover(int slot)
    {
        if (slot == hover) return;
        hover = slot;
        const auto binding = quickslots.mapping(slot);
        if (slot >= 0 && binding.type == KeyType::SKILL && binding.action > 0)
        {
            const int32_t id = binding.action;
            UI::get().show_skill(Tooltip::ACTIONBAR, id, skills ? skills->get_level(id) : 0,
                skills ? skills->get_masterlevel(id) : 0, skills ? skills->get_expiration(id) : 0);
        }
        else if (slot >= 0 && binding.type == KeyType::ITEM && binding.action > 0)
            UI::get().show_item(Tooltip::ACTIONBAR, binding.action);
        else
            UI::get().clear_tooltip(Tooltip::ACTIONBAR);
    }

    void UIActionBar::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        quickslots.update();
        pages.refresh(quickslots, UnifiedHudLayout::ACTION_CELLS);
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
        cells = layout.action_cells;
        auto& prev = static_cast<MapleButton&>(*buttons.at(BT_PREV));
        auto& next = static_cast<MapleButton&>(*buttons.at(BT_NEXT));
        prev.fit(layout.action_prev);
        next.fit(layout.action_next);
        prev.set_active(pages.paged());
        next.set_active(pages.paged());
    }
}
