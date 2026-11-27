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
    // Sizes: docs/mobile-ui/unified-ui.md#gameplay-hud. Touch hit boxes are at least 44 CSS px.
    struct UnifiedHudLayout
    {
        using Rect = Rectangle<int16_t>;
        enum IconButton : size_t { MENU, INVENTORY, QUESTS, CASHSHOP, ICON_BUTTONS };
        static constexpr size_t SKILL_CELLS = 6;
        static constexpr size_t ACTION_CELLS = 12;
        // Rows the party menu column holds (Party, Invite, Leave).
        static constexpr size_t PARTY_MENU_ROWS = 3;

        bool touch = false;
        bool quest_collapsed = false;

        // Top left: level badge, then the name and bars beside it; status bounds them all.
        Rect status, badge, name, hp_bar, mp_bar, buffs, quest, quest_panel;
        // Top right: icon row, map row (name, minimap toggle, world map), party button and its menu column.
        std::array<Rect, ICON_BUTTONS> icon_buttons{};
        Rect map_row, map_name, minimap_button, worldmap_button, minimap_card;
        Rect party_button, party_menu;
        // Bottom: auto-battle button with its label pill, chat, and the EXP line with its label strip.
        Rect autobattle, autobattle_pill;
        Rect chat, chat_tray, exp, exp_label, notifications, panel;

        // Touch controls.
        Rect joystick, attack, jump, pickup, talk, potion, page;
        std::array<Rect, SKILL_CELLS> skills{};
        size_t skill_count = 0;

        // Desktop action bar.
        std::array<Rect, ACTION_CELLS> action_cells{};
        Rect action_prev, action_next;

        static UnifiedHudLayout current();
        // ui_per_css converts CSS pixels to UI pixels; scale shrinks shapes but not the boxes that fit text.
        static UnifiedHudLayout compute(Rect usable, double ui_per_css, bool touch, double scale = 1.0);
    };

    inline UnifiedHudLayout UnifiedHudLayout::current()
    {
        return compute(Constants::usable_ui(), Constants::ui_per_css(),
            Constants::touch_first(), Constants::hud_scale());
    }

    inline UnifiedHudLayout UnifiedHudLayout::compute(Rect usable, double ui_per_css, bool touch, double scale)
    {
        constexpr double QUARTER_TURN = 1.57079632679489661923;
        const auto text_px = [ui_per_css](double css) { return static_cast<int>(std::ceil(css * ui_per_css)); };
        const auto px = [&](double css) { return text_px(css * scale); };
        // A hit box of css pixels, raised to the 44 px touch target on touch.
        const auto hit = [&](double css) { return px(touch ? std::max(css, 44.0) : css); };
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
        const int chat_width = px(360), chat_height = touch ? target : px(28);
        const int auto_size = px(52), pill_height = text_px(16), pill_gap = px(2);
        const int auto_height = auto_size + pill_gap + pill_height, pill_half = text_px(29);
        // How far the pill reaches past each side of the button, and the width of both together.
        const int overhang = std::max(0, pill_half - auto_size / 2), auto_reach = auto_size + 2 * overhang;
        // The EXP line runs along the usable bottom edge; controls stay above its label strip.
        const int exp_top = usable.b() - px(3), label_top = exp_top - text_px(16);
        const int action_bottom = std::min(bottom, label_top - small_gap);
        const int icons_left = right - 4 * target - 3 * small_gap;
        const int button = hit(32), party_size = hit(40);

        // Right column: the icon row, then the map row ending at the right edge, then the party button.
        // Compact (short touch surfaces, where that column would cost skill cells): the map buttons
        // join the icon row on its left and the party button sits under them.
        struct Column { int row_right, row_top, party_top, bottom; };
        const auto column = [&](bool compact) {
            const int row_top = compact ? top : top + target + small_gap;
            const int party_top = row_top + button + small_gap;
            return Column{compact ? icons_left - gap : right, row_top, party_top,
                compact ? top + target : party_top + party_size};
        };
        const auto party_rect = [&](const Column& at) {
            return rect(at.row_right - party_size, at.party_top, at.row_right, at.party_top + party_size);
        };

        // Too short (for example, with the software keyboard open): keep chat only.
        const auto chat_only = [&]() {
            UnifiedHudLayout minimal;
            minimal.touch = touch;
            minimal.panel = layout.panel;
            minimal.chat = rect(left, bottom - chat_height, left + std::min(width, chat_width), bottom);
            minimal.chat_tray = rect(left, std::max(top, minimal.chat.b() - px(200)), minimal.chat.r(), minimal.chat.b());
            return minimal;
        };

        // The auto-battle button and its pill, bottom at b, right edge of both at r. The pill fits "Auto-Battle"
        // in A11B and may reach past the button's sides.
        const auto place_autobattle = [&](int r, int b) {
            r -= overhang;
            layout.autobattle = rect(r - auto_size, b - auto_height, r, b - pill_height - pill_gap);
            const int pill_left = layout.autobattle.get_horizontal().center() - pill_half;
            layout.autobattle_pill = rect(pill_left, b - pill_height, pill_left + 2 * pill_half, b);
        };
        const auto autobattle_left = [&]() { return std::min(layout.autobattle.l(), layout.autobattle_pill.l()); };

        bool compact = false;
        int action_top = action_bottom;
        int action_left = right;
        int left_limit = action_bottom;
        int cluster_top = action_bottom;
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
            // The most cells whose arc clears the column and leaves the potion, page, and auto-battle
            // beside the joystick.
            const auto fitting = [&](const Column& at) {
                const auto clear = [&](size_t n) {
                    if (cell(n, n - 1).t() < at.bottom + gap) return false;
                    for (size_t k = 0; k < n; ++k)
                        if (cell(n, k).overlaps(party_rect(at))) return false;
                    return potion_right(n) - target - auto_reach - 2 * gap >= layout.joystick.r() + gap;
                };
                size_t n = SKILL_CELLS;
                while (n > 0 && !clear(n)) --n;
                return n;
            };
            const size_t stacked = fitting(column(false)), squeezed = fitting(column(true));
            compact = squeezed > stacked;
            const size_t count = compact ? squeezed : stacked;
            layout.skill_count = count;
            for (size_t k = 0; k < count; ++k)
                layout.skills[k] = cell(count, k);

            const int potion_r = potion_right(count);
            layout.potion = rect(potion_r - target, action_bottom - target, potion_r, action_bottom);
            layout.page = rect(potion_r - target, action_bottom - 2 * target - gap, potion_r, action_bottom - target - gap);
            place_autobattle(layout.potion.l() - gap, action_bottom);
            if (autobattle_left() - gap < layout.joystick.r()) return chat_only();
            action_top = std::min<int>({inner_top, layout.page.t(), layout.autobattle.t()});
            action_left = autobattle_left();
            // The quest column leaves room for the chat button above the joystick, which may give up its
            // top down to a full knob travel (a third of its width) on each side of the base.
            left_limit = layout.joystick.b() - 2 * (layout.joystick.width() / 3) - target - gap;
            cluster_top = count > 0 ? std::min<int>(action_top, layout.skills[count - 1].t()) : action_top;
        }
        else
        {
            // Twelve cells right-aligned; the auto-battle button sits on their left, or above them when narrow.
            const int nav = std::max(16, px(20));
            const int fixed = 11 * small_gap + 2 * (nav + small_gap);
            const int cell = std::max(34, std::min(px(40), (width - fixed - auto_reach - gap) / 12));
            if (action_bottom - top < auto_height + gap + target) return chat_only();
            const int bar_width = 12 * cell + fixed;
            const int bar_left = std::max(left, right - bar_width);
            const int cell_top = action_bottom - cell;
            layout.action_prev = rect(bar_left, cell_top, bar_left + nav, action_bottom);
            for (size_t i = 0; i < ACTION_CELLS; ++i)
            {
                const int x = bar_left + nav + small_gap + static_cast<int>(i) * (cell + small_gap);
                layout.action_cells[i] = rect(x, cell_top, x + cell, action_bottom);
            }
            const int next_left = layout.action_cells.back().r() + small_gap;
            layout.action_next = rect(next_left, cell_top, next_left + nav, action_bottom);
            if (bar_left - gap - auto_reach >= left) place_autobattle(bar_left - gap, action_bottom);
            else place_autobattle(bar_left + auto_reach, cell_top - gap);
            action_top = std::min<int>(cell_top, layout.autobattle.t());
            action_left = std::min<int>(bar_left, autobattle_left());
            cluster_top = action_top;
        }

        // Desktop chat on the left of the bar, up to the auto-battle button; without room for its glyph and a
        // line of text it rises above the bar. Touch chat is a round button placed after the quest tracker.
        if (!touch)
        {
            const int chat_right = std::min(left + chat_width, action_left - gap);
            if (chat_right - left >= px(160))
                layout.chat = rect(left, action_bottom - chat_height, chat_right, action_bottom);
            else
            {
                layout.chat = rect(left, action_top - gap - chat_height, std::min(right, left + chat_width),
                    action_top - gap);
                left_limit = std::min<int>(left_limit, layout.chat.t());
            }
        }

        // Right column.
        const Column at = column(compact);
        for (size_t i = 0; i < ICON_BUTTONS; ++i)
        {
            const int x = icons_left + static_cast<int>(i) * (target + small_gap);
            layout.icon_buttons[i] = rect(x, top, x + target, top + target);
        }
        layout.worldmap_button = rect(at.row_right - button, at.row_top, at.row_right, at.row_top + button);
        layout.minimap_button = rect(layout.worldmap_button.l() - small_gap - button, at.row_top,
            layout.worldmap_button.l() - small_gap, at.row_top + button);
        layout.party_button = party_rect(at);
        const int menu_height = static_cast<int>(PARTY_MENU_ROWS) * hit(32) + 2 * small_gap;
        layout.party_menu = rect(layout.party_button.l() - gap - px(120), at.party_top, layout.party_button.l() - gap,
            std::min(bottom, at.party_top + menu_height));

        // Top left: badge, then the name and bars, which leave the map name some room in the compact row.
        // Two gaps keep the bar values clear of the map name.
        layout.badge = rect(left, top, left + text_px(44), top + text_px(52));
        const int bars_left = layout.badge.r() + gap;
        const int bars_limit = compact ? layout.minimap_button.l() - small_gap - px(60) - 2 * gap : icons_left - gap;
        const int bars_right = bars_left + std::clamp(bars_limit - bars_left, target, px(180));
        const int hp_top = top + px(26), mp_top = hp_top + px(8) + px(6);
        layout.name = rect(bars_left, top, bars_right, top + px(20));
        layout.hp_bar = rect(bars_left, hp_top, bars_right, hp_top + px(8));
        layout.mp_bar = rect(bars_left, mp_top, bars_right, mp_top + px(6));
        layout.status = rect(left, top, bars_right, layout.badge.b());
        layout.buffs = rect(left, layout.status.b() + small_gap, layout.status.r(), layout.status.b() + small_gap + px(24));
        layout.map_name = rect(std::max(layout.status.r() + 2 * gap, layout.minimap_button.l() - small_gap - px(200)),
            at.row_top, layout.minimap_button.l() - small_gap, at.row_top + button);
        layout.map_row = rect(layout.map_name.empty() ? layout.minimap_button.l() : layout.map_name.l(), at.row_top,
            at.row_right, at.row_top + button);

        const int quest_top = layout.buffs.b() + small_gap;
        const int quest_height = px(120);
        const int quest_right = left + std::min(px(260), width / 2);
        layout.quest_collapsed = quest_top + quest_height + gap > left_limit;
        if (!layout.quest_collapsed)
            layout.quest = rect(left, quest_top, quest_right, quest_top + quest_height);
        else if (quest_top + target + gap <= left_limit)
        {
            layout.quest = rect(left, quest_top, quest_right, quest_top + target);
            layout.quest_panel = rect(left, layout.quest.b() + gap, left + std::min(width, px(240)),
                std::min(bottom, layout.quest.b() + gap + px(160)));
        }

        if (touch)
        {
            // Touch chat: a round button at the left edge, above the joystick and below the quest tracker. The
            // joystick's top moves down when they need the room.
            const int above = (layout.quest.empty() ? layout.buffs.b() : layout.quest.b()) + gap;
            const int chat_top = std::max(above, layout.joystick.t() - gap - target);
            layout.chat = rect(left, chat_top, left + target, chat_top + target);
            layout.joystick = rect(left, std::max<int>(layout.joystick.t(), layout.chat.b() + gap), layout.joystick.r(),
                layout.joystick.b());
        }
        // The open tray keeps the full chat width from the left edge and grows up from the chat's bottom.
        layout.chat_tray = rect(left, std::max(top, layout.chat.b() - px(200)), left + std::min(width, chat_width),
            layout.chat.b());

        // The minimap card hangs under the party button, above the bottom-right controls when they leave room.
        const int card_top = layout.party_button.b() + small_gap;
        const int card_bottom = cluster_top - gap - card_top >= px(48) ? std::min(card_top + px(160), cluster_top - gap) :
            std::min(card_top + px(160), bottom);
        layout.minimap_card = rect(std::max(left, at.row_right - std::min(px(300), width / 2)), card_top, at.row_right,
            card_bottom);

        layout.exp = rect(usable.l(), exp_top, usable.r(), usable.b());
        layout.exp_label = rect(usable.l(), label_top, usable.l() + std::min<int>(usable.width(), text_px(140)), exp_top);
        const int notice_top = std::max<int>(layout.status.b(), layout.party_button.b()) + gap;
        layout.notifications = rect(left + width / 4, notice_top, right - width / 4,
            std::min(notice_top + px(100), action_top - gap));
        return layout;
    }
}
