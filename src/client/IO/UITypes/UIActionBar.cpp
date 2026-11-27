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
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"

#include "../../Constants.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        constexpr int FLASH_TICKS = 150 / Constants::TIMESTEP;
        constexpr Color FLASH{0xEE754666u};
        constexpr Color IDLE_DOT{0xFFFFFFB3u};
        // Page dot diameter and gap, CSS px.
        constexpr double DOT = 6;
    }

    UIActionBar::UIActionBar(const Keyboard& keyboard, const Inventory* inventory,
        QuickslotModel::Cooldown cooldown, const Skillbook* in_skills)
        : UIElement({}, {}), quickslots(keyboard, inventory, std::move(cooldown)), skills(in_skills)
    {
        buttons[BT_PREV] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_LEFT);
        buttons[BT_NEXT] = std::make_unique<GlyphButton>(UIIcons::Glyph::CHEVRON_RIGHT);
        update_layout();
    }

    void UIActionBar::draw(float alpha) const
    {
        if (Constants::touch_first()) return;
        for (size_t cell = 0; cell < cells.size(); ++cell)
            if (cells[cell].width() > 0) draw_cell(cells[cell], pages.slot_at(cell));
        if (pages.paged())
        {
            // HUD_FILL backs keep the arrows readable over bright scenes.
            for (const auto id : {BT_PREV, BT_NEXT})
                UIStyle::draw_rounded(buttons.at(id)->bounds(position), UIStyle::CARD_RADIUS, UIStyle::HUD_FILL);
            draw_page_dots();
        }
        draw_buttons(alpha);
    }

    void UIActionBar::draw_page_dots() const
    {
        // Centred under the cells, between the bar and the EXP line.
        const auto size = Constants::hud_pixels(DOT), gap = Constants::hud_pixels(DOT);
        const auto count = static_cast<int>(pages.page_count());
        int left = (cells.front().l() + cells.back().r() - count * size - (count - 1) * gap) / 2;
        const auto top = static_cast<int16_t>(cells.front().b() + Constants::hud_pixels(3));
        for (int page = 0; page < count; ++page, left += size + gap)
        {
            const Rect dot(static_cast<int16_t>(left), static_cast<int16_t>(left + size), top,
                static_cast<int16_t>(top + size));
            UIStyle::draw_circle({dot.getlt() + Point<int16_t>(1, 1), dot.getrb() + Point<int16_t>(1, 1)}, UIStyle::SHADOW);
            UIStyle::draw_circle(dot, static_cast<size_t>(page) == pages.page() ? UIStyle::ORANGE : IDLE_DOT);
        }
    }

    void UIActionBar::draw_cell(const Rect& area, int slot) const
    {
        const auto mapping = quickslots.mapping(slot);
        const auto* icon = slot >= 0 ? quickslots.icon(slot) : nullptr;
        const auto glyph = binding_glyph(mapping);
        const bool hovered = slot >= 0 && slot == hover;
        // Skill and item cells show their icon alone until hovered; actions and empty cells sit on HUD_FILL.
        if (!icon || hovered)
            UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS,
                hovered ? UIStyle::shade(UIStyle::HUD_FILL, 0.06f) : UIStyle::HUD_FILL);
        if (icon)
        {
            const auto size = std::min(area.width(), area.height());
            const auto padding = static_cast<int16_t>(std::max(0, (size - 32) / 2));
            icon->draw_scaled(area.getlt() + Point<int16_t>(padding, padding), std::min(1.0f, size / 32.0f));
        }
        else
            UIIcons::draw_glyph(glyph.value_or(UIIcons::Glyph::PLUS), area, Color::WHITE, true);
        if (slot < 0) return;

        if (const auto remaining = quickslots.cooldown(slot); remaining > 0)
        {
            UIStyle::draw_cooldown(area, quickslots.cooldown_fraction(slot), UIStyle::TRACK);
            Text seconds(Text::A12B, Text::CENTER, Text::WHITE, std::to_string(remaining));
            draw_text_in(seconds, area, Text::CENTER, Color::WHITE, true);
        }
        else if (mapping.type != KeyType::NONE && !quickslots.usable(slot))
            UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::TRACK);

        if (flash_ticks > 0 && quickslots.key(slot) == flash_key)
            UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, FLASH);

        if (const auto count = quickslots.count(slot); count >= 0)
        {
            Text label(Text::A11B, Text::RIGHT, Text::WHITE, std::to_string(count));
            draw_text_in(label, {area.l(), static_cast<int16_t>(area.r() - 3), static_cast<int16_t>(area.b() - 16),
                static_cast<int16_t>(area.b() - 2)}, Text::RIGHT, Color::WHITE, true);
        }
        if (const auto& label = quickslots.key_label(slot); !label.empty())
            draw_key_chip(area, label);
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
        for (const auto [id, area] : {std::pair{BT_PREV, layout.action_prev}, std::pair{BT_NEXT, layout.action_next}})
        {
            auto& button = static_cast<GlyphButton&>(*buttons.at(id));
            button.place(area);
            button.set_active(button.is_active() && pages.paged());
        }
    }
}
