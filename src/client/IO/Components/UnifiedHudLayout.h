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
#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace jrc
{
    // Every in-game HUD rectangle in UI pixels. Input only changes the bottom action area.
    struct UnifiedHudLayout
    {
        using Rect = Rectangle<int16_t>;
        enum IconButton : size_t { MENU, INVENTORY, QUESTS, CASHSHOP, ICON_BUTTONS };
        static constexpr size_t SKILL_CELLS = 6;
        static constexpr size_t ACTION_CELLS = 12;

        bool touch = false;
        bool minimap_collapsed = false;
        bool quest_collapsed = false;

        Rect status, buffs, quest, quest_panel, minimap, minimap_panel;
        std::array<Rect, ICON_BUTTONS> icon_buttons{};
        Rect exp, chat, chat_tray, notifications, panel;

        // Touch controls.
        Rect joystick, attack, jump, pickup, talk, potion, page;
        std::array<Rect, SKILL_CELLS> skills{};
        size_t skill_count = 0;

        // Desktop action bar.
        std::array<Rect, ACTION_CELLS> action_cells{};
        Rect action_prev, action_next;

        static UnifiedHudLayout current();
        // ui_per_css converts CSS pixels to UI pixels.
        static UnifiedHudLayout compute(Rect usable, double ui_per_css, bool touch);
    };

    inline UnifiedHudLayout UnifiedHudLayout::current()
    {
        return compute(Constants::usable_ui(), Constants::viewwidth() / Constants::csswidth(),
            Constants::touch_first());
    }

    inline UnifiedHudLayout UnifiedHudLayout::compute(Rect usable, double ui_per_css, bool touch)
    {
        constexpr double QUARTER_TURN = 1.57079632679489661923;
        const auto px = [ui_per_css](double css) { return static_cast<int>(std::ceil(css * ui_per_css)); };
        const auto rect = [](int l, int t, int r, int b) -> Rect {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        };
        const int gap = px(8), small_gap = px(4), target = px(44);
        const int left = usable.l() + gap, right = usable.r() - gap;
        const int top = usable.t() + gap, bottom = usable.b() - gap;

        UnifiedHudLayout layout;
        layout.touch = touch;
        if (right - left < target || bottom - top < target) return layout;
        layout.panel = rect(left, top, right, bottom);

        const int width = right - left;
        const int exp_height = px(12);
        const int action_bottom = bottom - exp_height - small_gap;
        const int icons_left = right - 4 * target - 3 * small_gap;
        const int map_height = px(160);
        const int expanded_row = top + map_height + gap + target;
        const int collapsed_row = top + target;

        // Too short (for example, with the software keyboard open): keep chat only.
        const auto chat_only = [&]() {
            UnifiedHudLayout minimal;
            minimal.touch = touch;
            minimal.panel = layout.panel;
            minimal.chat = rect(left, bottom - target, left + std::min(width, touch ? target : px(320)), bottom);
            const int tray_bottom = touch ? bottom : minimal.chat.t() - gap;
            minimal.chat_tray = rect(left, std::max(top, tray_bottom - px(210)),
                left + std::min(width, px(360)), tray_bottom);
            return minimal;
        };

        int action_top = action_bottom;
        int action_left = right;
        int left_limit = action_bottom;
        if (touch)
        {
            const int attack = px(72), jump = px(56), joystick = 3 * target;
            if (action_bottom - top < joystick + gap + target) return chat_only();
            layout.joystick = rect(left, action_bottom - joystick, left + joystick, action_bottom);
            const int attack_l = right - attack, attack_t = action_bottom - attack;
            layout.attack = rect(attack_l, attack_t, right, action_bottom);
            layout.jump = rect(attack_l - gap - jump, action_bottom - jump, attack_l - gap, action_bottom);
            layout.pickup = rect(right - target, attack_t - gap - target, right, attack_t - gap);
            layout.talk = rect(attack_l - gap - target, attack_t - gap - target, attack_l - gap, attack_t - gap);
            const int inner_top = layout.talk.t();

            // Skill cells sit on a quarter arc outside the inner controls, lowest first.
            const double cx = right - attack / 2.0, cy = action_bottom - attack / 2.0;
            const double inner = std::sqrt(2.0) * (attack / 2.0 + 2 * gap + 1.5 * target);
            const auto step = [](size_t n) { return QUARTER_TURN / (std::max<size_t>(n, 4) - 1); };
            const auto radius = [&](size_t n) {
                double spread = 1;
                for (size_t k = 0; k + 1 < std::max<size_t>(n, 4); ++k)
                    spread = std::min(spread, std::max(std::cos(k * step(n)) - std::cos((k + 1) * step(n)),
                        std::sin((k + 1) * step(n)) - std::sin(k * step(n))));
                return std::ceil(std::max(inner, (target + gap) / spread));
            };
            const auto cell = [&](size_t n, size_t k) {
                const int x = static_cast<int>(std::lround(cx - radius(n) * std::cos(k * step(n)))) - target / 2;
                const int y = static_cast<int>(std::lround(cy - radius(n) * std::sin(k * step(n)))) - target / 2;
                return rect(x, y, x + target, y + target);
            };
            const auto potion_right = [&](size_t n) { return static_cast<int>(cx - radius(n)) - target / 2 - gap; };
            const auto fitting = [&](int row_bottom) {
                size_t n = SKILL_CELLS;
                while (n > 0 && (cell(n, n - 1).t() < row_bottom + gap ||
                    potion_right(n) - target - gap < layout.joystick.r() + 2 * gap + target))
                    --n;
                return n;
            };
            const size_t expanded = fitting(expanded_row), collapsed = fitting(collapsed_row);
            layout.minimap_collapsed = expanded_row + gap > inner_top || expanded < collapsed;
            layout.skill_count = layout.minimap_collapsed ? collapsed : expanded;
            for (size_t k = 0; k < layout.skill_count; ++k)
                layout.skills[k] = cell(layout.skill_count, k);

            const int potion_r = potion_right(layout.skill_count);
            layout.potion = rect(potion_r - target, action_bottom - target, potion_r, action_bottom);
            layout.page = rect(potion_r - target, action_bottom - 2 * target - gap, potion_r, action_bottom - target - gap);
            if (layout.potion.l() - gap < layout.joystick.r()) return chat_only();
            action_top = std::min<int>(inner_top, layout.page.t());
            action_left = layout.potion.l();
            left_limit = layout.joystick.t();
        }
        else
        {
            const int nav = std::max(16, px(20));
            const int fixed = 11 * small_gap + 2 * (nav + small_gap);
            const int cell = std::max(34, std::min(px(40), (width - target - gap - fixed) / 12));
            if (action_bottom - top < cell + gap + target) return chat_only();
            const int bar_width = 12 * cell + fixed;
            const int bar_max = std::max(left, right - bar_width);
            const int bar_left = std::clamp((left + right - bar_width) / 2, std::min(left + target + gap, bar_max), bar_max);
            const int cell_top = action_bottom - cell;
            layout.action_prev = rect(bar_left, cell_top, bar_left + nav, action_bottom);
            for (size_t i = 0; i < ACTION_CELLS; ++i)
            {
                const int x = bar_left + nav + small_gap + static_cast<int>(i) * (cell + small_gap);
                layout.action_cells[i] = rect(x, cell_top, x + cell, action_bottom);
            }
            const int next_left = layout.action_cells.back().r() + small_gap;
            layout.action_next = rect(next_left, cell_top, next_left + nav, action_bottom);
            action_top = cell_top;
            action_left = bar_left;
            layout.minimap_collapsed = expanded_row + gap > action_top;
        }

        // Chat preview beside the left control or bar.
        const int chat_left = touch ? layout.joystick.r() + gap : left;
        const int chat_right = std::min(chat_left + px(320), action_left - gap);
        if (chat_right - chat_left >= target)
            layout.chat = rect(chat_left, action_bottom - target, chat_right, action_bottom);
        else
            layout.chat = rect(left, left_limit - gap - target, left + target, left_limit - gap);
        if (layout.chat.l() == left) left_limit = std::min<int>(left_limit, layout.chat.t());
        const int tray_bottom = touch ? bottom : layout.chat.t() - gap;
        layout.chat_tray = rect(left, std::max(top, tray_bottom - px(210)), left + std::min(width, px(360)), tray_bottom);

        // Top right: minimap above the icon row, or a launcher beside it under height pressure.
        const int icons_top = layout.minimap_collapsed ? top : top + map_height + gap;
        for (size_t i = 0; i < ICON_BUTTONS; ++i)
        {
            const int x = icons_left + static_cast<int>(i) * (target + small_gap);
            layout.icon_buttons[i] = rect(x, icons_top, x + target, icons_top + target);
        }
        int top_right_left = icons_left;
        if (layout.minimap_collapsed)
        {
            const int launcher = std::clamp(icons_left - left - 2 * gap - px(160), target, px(100));
            layout.minimap = rect(icons_left - gap - launcher, top, icons_left - gap, top + target);
            top_right_left = layout.minimap.l();
            const int popover_top = collapsed_row + gap;
            layout.minimap_panel = rect(std::max(left, right - px(240)), popover_top, right,
                std::min(bottom, popover_top + px(160)));
        }
        else
            layout.minimap = rect(icons_left, top, right, top + map_height);

        // Top left: status, buffs, then the quest tracker or its launcher.
        const int status_width = std::max(target, std::min(px(240), top_right_left - gap - left));
        layout.status = rect(left, top, left + status_width, top + px(56));
        layout.buffs = rect(left, layout.status.b() + small_gap, layout.status.r(), layout.status.b() + small_gap + 32);
        const int quest_top = layout.buffs.b() + small_gap;
        const int quest_height = px(120);
        layout.quest_collapsed = quest_top + quest_height + gap > left_limit;
        if (!layout.quest_collapsed)
            layout.quest = rect(left, quest_top, layout.status.r(), quest_top + quest_height);
        else if (quest_top + target + gap <= left_limit)
        {
            layout.quest = rect(left, quest_top, layout.status.r(), quest_top + target);
            layout.quest_panel = rect(left, layout.quest.b() + gap, left + std::min(width, px(240)),
                std::min(bottom, layout.quest.b() + gap + px(160)));
        }

        layout.exp = rect(left, bottom - exp_height, right, bottom);
        const int notice_top = std::max<int>(layout.status.b(), icons_top + target) + gap;
        layout.notifications = rect(left + width / 4, notice_top, right - width / 4,
            std::min(notice_top + px(100), action_top - gap));
        return layout;
    }
}
