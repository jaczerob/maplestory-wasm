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
#include <utility>

namespace jrc
{
    // Every in-game HUD rectangle in UI pixels. Input only changes the bottom action area.
    // Sizes: docs/mobile-ui/unified-ui.md#gameplay-hud. Touch hit boxes of Attack, Jump, skill and item cells are at
    // least 44 CSS px (items 40); smaller touch buttons grow their hit boxes into the gaps around their faces.
    struct UnifiedHudLayout
    {
        using Rect = Rectangle<int16_t>;
        enum IconButton : size_t { MENU, INVENTORY, QUESTS, CASHSHOP, ICON_BUTTONS };
        static constexpr size_t SKILL_CELLS = 4;
        static constexpr size_t ITEM_CELLS = 4;
        static constexpr size_t ACTION_CELLS = 12;
        // Rows the party menu column holds (Party, Invite, Leave).
        static constexpr size_t PARTY_MENU_ROWS = 3;

        bool touch = false;
        bool quest_collapsed = false;

        // Top left: level badge, then the name and bars beside it; status bounds them all.
        Rect status, badge, name, hp_bar, mp_bar, buffs, quest, quest_panel;
        // Top right: icon row (on touch over a dark band reaching the screen's top and right edges), map row (name,
        // minimap toggle, world map), party button and its menu column.
        std::array<Rect, ICON_BUTTONS> icon_buttons{};
        Rect band, map_row, map_name, minimap_button, worldmap_button, minimap_card;
        Rect party_button, party_menu;
        // Bottom: the round auto-battle button, chat, and the EXP line along the screen's bottom with its label strip.
        Rect autobattle;
        Rect chat, chat_tray, exp, exp_label, notifications, panel;

        // Touch controls: Attack and Jump at the bottom right, the skill arc around Attack, page_button over Jump
        // (page_dots, above it, spans its visible circle), and the item row above the arc. Talk sits left of the
        // arc's second cell; its rect exists whether or not an NPC is near.
        Rect joystick, attack, jump, talk, page_button, page_dots;
        std::array<Rect, SKILL_CELLS> skills{};
        size_t skill_count = 0;
        std::array<Rect, ITEM_CELLS> items{};
        size_t item_count = 0;

        // Desktop action bar.
        std::array<Rect, ACTION_CELLS> action_cells{};
        Rect action_prev, action_next;

        // The drawn shapes inside the hit boxes above (equal on desktop), and the icon glyph's size (0: the default).
        Rect minimap_face, worldmap_face, party_face, autobattle_face, chat_face;
        std::array<Rect, ITEM_CELLS> item_faces{};
        int16_t icon_glyph = 0;

        static UnifiedHudLayout current();
        // ui_per_css converts CSS pixels to UI pixels; scale shrinks shapes but not the boxes that fit text.
        static UnifiedHudLayout compute(Rect usable, double ui_per_css, bool touch, double scale = 1.0,
            Rect screen = Constants::screen_ui());
    };

    inline UnifiedHudLayout UnifiedHudLayout::current()
    {
        return compute(Constants::usable_ui(), Constants::ui_per_css(),
            Constants::touch_first(), Constants::hud_scale());
    }

    inline UnifiedHudLayout UnifiedHudLayout::compute(Rect usable, double ui_per_css, bool touch, double scale,
        Rect screen)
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
        // Touch hugs the safe area as MSM does: a 2 px side edge and the badge on the top edge.
        const int edge = touch ? px(2) : gap;
        const int left = usable.l() + edge, right = usable.r() - edge;
        const int top = usable.t() + (touch ? 0 : gap), bottom = usable.b() - edge;
        // Touch hit boxes grow into the small gap around their faces and stay a pixel apart.
        const int pad = touch ? (small_gap - 1) / 2 : 0;
        const auto grow = [&](const Rect& face) {
            return rect(face.l() - pad, face.t() - pad, face.r() + pad, face.b() + pad);
        };

        UnifiedHudLayout layout;
        layout.touch = touch;
        if (right - left < target || bottom - top < target) return layout;
        layout.panel = rect(left, top, right, bottom);

        const int width = right - left;
        // Touch chat shows a 20 tall bar at the bottom of a 32 tall hit box.
        const int chat_width = px(360), chat_height = px(touch ? 32 : 28), chat_min = 2 * target;
        const auto chat_face = [&](const Rect& chat) {
            return rect(chat.l(), chat.b() - px(touch ? 20 : 28), chat.r(), chat.b());
        };
        // The EXP line runs along the screen's bottom edge through the safe insets; its label strip sits on it from
        // the left safe edge, and controls stay above the strip.
        const int exp_top = screen.b() - px(touch ? 4 : 3), label_top = exp_top - text_px(16);
        const int action_bottom = std::min(bottom, label_top - small_gap);

        // Right column: the icon row (touch: 32 apart on a 38 tall band), the map row under it ending at the right
        // edge, then the party button.
        const int icon_step = touch ? px(32) : target + small_gap, icon_width = touch ? icon_step - 1 : target;
        const int icon_height = touch ? px(38) : target;
        const int icons_left = right - static_cast<int>(ICON_BUTTONS - 1) * icon_step - icon_width;
        const int row_top = top + icon_height + small_gap, map_size = px(touch ? 21 : 32);
        const int party_top = row_top + map_size + small_gap, party_size = px(touch ? 25 : 40);
        layout.worldmap_face = rect(right - map_size, row_top, right, row_top + map_size);
        layout.minimap_face = rect(layout.worldmap_face.l() - small_gap - map_size, row_top,
            layout.worldmap_face.l() - small_gap, row_top + map_size);
        layout.party_face = rect(right - party_size, party_top, right, party_top + party_size);
        layout.worldmap_button = grow(layout.worldmap_face);
        layout.minimap_button = grow(layout.minimap_face);
        layout.party_button = grow(layout.party_face);

        // Too short (for example, with the software keyboard open): keep chat only.
        const auto chat_only = [&]() {
            UnifiedHudLayout minimal;
            minimal.touch = touch;
            minimal.panel = layout.panel;
            minimal.chat = rect(left, bottom - chat_height, left + std::min(width, chat_width), bottom);
            minimal.chat_face = chat_face(minimal.chat);
            minimal.chat_tray = rect(left, std::max(top, minimal.chat.b() - px(200)), minimal.chat.r(), minimal.chat.b());
            return minimal;
        };

        int action_top = action_bottom;
        int action_left = right;
        int left_limit = action_bottom;
        int cluster_top = action_bottom;
        const int quest_right = left + std::min(px(260), width / 2);
        if (touch)
        {
            // MSM's cluster: Attack and Jump side by side 4 inside the right edge, and four skill cells on an arc
            // around Attack at these angles (degrees counter-clockwise from the right, lowest first).
            constexpr std::array<double, SKILL_CELLS> ANGLES{198, 152, 106, 62};
            const int circle = px(70), cell = px(48), item = px(38), inner = usable.r() - small_gap;
            const auto turn = [](double degrees) { return degrees * QUARTER_TURN / 90; };
            // About 80 from Attack's centre; more only when rounding would make neighbouring hit boxes touch.
            double spread = 1;
            for (size_t k = 0; k + 1 < SKILL_CELLS; ++k)
                spread = std::min(spread, std::max(std::abs(std::cos(turn(ANGLES[k])) - std::cos(turn(ANGLES[k + 1]))),
                    std::abs(std::sin(turn(ANGLES[k])) - std::sin(turn(ANGLES[k + 1])))));
            const double radius = std::max<double>(px(80), (cell + 2) / spread);
            // Cell centres from Attack's centre (y down); Attack rises until the lowest cell ends on action_bottom.
            std::array<std::pair<int, int>, SKILL_CELLS> offsets{};
            int sink = circle - circle / 2;
            for (size_t k = 0; k < SKILL_CELLS; ++k)
            {
                offsets[k] = {static_cast<int>(std::lround(radius * std::cos(turn(ANGLES[k])))),
                    -static_cast<int>(std::lround(radius * std::sin(turn(ANGLES[k]))))};
                sink = std::max(sink, offsets[k].second + cell - cell / 2);
            }
            const int cy = action_bottom - sink, circle_t = cy - circle / 2;
            layout.jump = rect(inner - circle, circle_t, inner, circle_t + circle);
            layout.attack = rect(layout.jump.l() - small_gap - circle, circle_t, layout.jump.l() - small_gap,
                circle_t + circle);
            const int cx = layout.attack.l() + circle / 2;
            int arc_top = cy;
            for (size_t k = 0; k < SKILL_CELLS; ++k)
            {
                const int x = cx + offsets[k].first - cell / 2, y = cy + offsets[k].second - cell / 2;
                layout.skills[k] = rect(x, y, x + cell, y + cell);
                arc_top = std::min(arc_top, y);
            }
            layout.skill_count = SKILL_CELLS;

            // The swap button's 25 circle sits right-aligned over Jump; its hit box reaches the usable edge, and the
            // dots' strip above spans the circle.
            const int swap = px(25), swap_b = layout.jump.t() - small_gap;
            layout.page_button = rect(inner - swap - pad, swap_b - swap - pad, usable.r(), swap_b + pad);
            layout.page_dots = rect(inner - swap, layout.page_button.t() - px(12), inner, layout.page_button.t());

            // The item row: four 38 cells, 4 apart, 25 above the arc and below the map row, right-aligned with Jump
            // or, when the party button reaches the row, on its left.
            const int row_b = arc_top - px(25), row_t = row_b - item;
            if (row_t - pad <= layout.worldmap_button.b()) return chat_only();
            const int row_r = layout.party_button.b() >= row_t - pad ? layout.party_button.l() - small_gap : inner;
            layout.item_count = ITEM_CELLS;
            for (size_t i = 0; i < ITEM_CELLS; ++i)
            {
                const int x = row_r - static_cast<int>(ITEM_CELLS - i) * (item + small_gap) + small_gap;
                layout.item_faces[i] = rect(x, row_t, x + item, row_b);
                layout.items[i] = grow(layout.item_faces[i]);
            }

            // Talk, drawn only near an NPC, sits left of the arc's second cell, clear of the rows above and below.
            const auto& beside = layout.skills[1];
            const int talk_t = beside.get_vertical().center() - target / 2;
            layout.talk = rect(beside.l() - small_gap - target, talk_t, beside.l() - small_gap, talk_t + target);

            // Bottom row: the joystick zone, whose ring (two thirds of it) is 140 across, centred 125 from the left
            // edge and 110 above the bottom; then Auto-Battle (32) and the chat bar on its right, centred between the
            // zone and the arc and bottom-aligned with the lowest cell. When the row needs room, the zone moves left,
            // then narrows.
            const int auto_size = px(32), row_end = layout.skills[0].l() - small_gap;
            const int zone_end = row_end - (pad + auto_size + small_gap + chat_min) - small_gap;
            const int half = std::min(px(105), (zone_end - left) / 2);
            if (2 * half < 3 * target) return chat_only();
            const int stick_x = std::min(usable.l() + px(125), zone_end - half);
            const int stick_y = std::min(usable.b() - px(110), action_bottom - half);
            layout.joystick = rect(stick_x - half, stick_y - half, stick_x + half, stick_y + half);
            const int row_start = layout.joystick.r() + small_gap;
            const int chat_w = std::min(px(195), row_end - row_start - pad - auto_size - small_gap);
            const int auto_l = row_start + pad + (row_end - row_start - pad - auto_size - small_gap - chat_w) / 2;
            layout.autobattle_face = rect(auto_l, action_bottom - auto_size, auto_l + auto_size, action_bottom);
            layout.autobattle = grow(layout.autobattle_face);
            const int chat_l = layout.autobattle_face.r() + small_gap;
            layout.chat = rect(chat_l, action_bottom - chat_height, chat_l + chat_w, action_bottom);

            action_top = std::min<int>(layout.attack.t(), layout.autobattle.t());
            cluster_top = std::min<int>(layout.items[0].t(), layout.talk.t());
            // The quest column ends above the joystick, which may give up its top down to a full knob travel (a third
            // of its width) on each side of the base, and above the item row and Talk where they meet it.
            left_limit = layout.joystick.b() - 2 * (layout.joystick.width() / 3);
            for (const Rect& control : {layout.items[0], layout.talk})
                if (control.l() < quest_right + gap) left_limit = std::min<int>(left_limit, control.t());
        }
        else
        {
            // Twelve cells in two right-aligned rows of six between the page arrows; the auto-battle button sits
            // on their left, or above them when narrow.
            constexpr int COLUMNS = static_cast<int>(ACTION_CELLS / 2);
            const int auto_size = target;
            const auto place_autobattle = [&](int r, int b) { layout.autobattle = rect(r - auto_size, b - auto_size, r, b); };
            const int nav = std::max(16, px(20));
            const int fixed = (COLUMNS - 1) * small_gap + 2 * (nav + small_gap);
            const int cell = std::max(34, std::min(px(40), (width - fixed - auto_size - gap) / COLUMNS));
            const int bar_top = action_bottom - 2 * cell - small_gap;
            if (bar_top - top < gap + target) return chat_only();
            const int bar_left = std::max(left, right - (COLUMNS * cell + fixed));
            layout.action_prev = rect(bar_left, bar_top, bar_left + nav, action_bottom);
            for (size_t i = 0; i < ACTION_CELLS; ++i)
            {
                const int x = bar_left + nav + small_gap + static_cast<int>(i) % COLUMNS * (cell + small_gap);
                const int y = bar_top + static_cast<int>(i) / COLUMNS * (cell + small_gap);
                layout.action_cells[i] = rect(x, y, x + cell, y + cell);
            }
            const int next_left = layout.action_cells.back().r() + small_gap;
            layout.action_next = rect(next_left, bar_top, next_left + nav, action_bottom);
            if (bar_left - gap - auto_size >= left) place_autobattle(bar_left - gap, action_bottom);
            else place_autobattle(bar_left + auto_size, bar_top - gap);
            layout.autobattle_face = layout.autobattle;
            action_top = std::min<int>(bar_top, layout.autobattle.t());
            action_left = std::min<int>(bar_left, layout.autobattle.l());
            cluster_top = action_top;

            // Chat on the left of the bar, up to the auto-battle button; without room for its glyph and a line of
            // text it rises above the bar.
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
        layout.chat_face = chat_face(layout.chat);

        // The icon row, over its band on touch.
        for (size_t i = 0; i < ICON_BUTTONS; ++i)
        {
            const int x = icons_left + static_cast<int>(i) * icon_step;
            layout.icon_buttons[i] = rect(x, top, x + icon_width, top + icon_height);
        }
        if (touch)
        {
            layout.band = rect(icons_left - small_gap, screen.t(), screen.r(), top + icon_height);
            layout.icon_glyph = static_cast<int16_t>(px(30));
        }
        const int menu_height = static_cast<int>(PARTY_MENU_ROWS) * hit(32) + 2 * small_gap;
        layout.party_menu = rect(layout.party_button.l() - gap - px(120), layout.party_button.t(),
            layout.party_button.l() - gap, std::min(bottom, layout.party_button.t() + menu_height));

        // Top left: badge, then the name and bars, which end before the icon row.
        // Two gaps keep the bar values clear of the map name.
        layout.badge = rect(left, top, left + text_px(44), top + text_px(52));
        const int bars_left = layout.badge.r() + gap;
        const int bars_right = bars_left + std::clamp(icons_left - gap - bars_left, target, px(180));
        const int hp_top = top + px(26), mp_top = hp_top + px(8) + px(6);
        layout.name = rect(bars_left, top, bars_right, top + px(20));
        layout.hp_bar = rect(bars_left, hp_top, bars_right, hp_top + px(8));
        layout.mp_bar = rect(bars_left, mp_top, bars_right, mp_top + px(6));
        layout.status = rect(left, top, bars_right, layout.badge.b());
        layout.buffs = rect(left, layout.status.b() + small_gap, layout.status.r(), layout.status.b() + small_gap + px(24));
        const auto& toggle = layout.minimap_button;
        layout.map_name = rect(std::max(layout.status.r() + 2 * gap, toggle.l() - small_gap - px(200)), toggle.t(),
            toggle.l() - small_gap, toggle.b());
        layout.map_row = rect(layout.map_name.empty() ? toggle.l() : layout.map_name.l(), toggle.t(),
            layout.worldmap_button.r(), toggle.b());

        const int quest_top = layout.buffs.b() + small_gap;
        const int quest_height = px(120);
        layout.quest_collapsed = quest_top + quest_height + gap > left_limit;
        if (!layout.quest_collapsed)
            layout.quest = rect(left, quest_top, quest_right, quest_top + quest_height);
        else if (quest_top + target + gap <= left_limit)
        {
            layout.quest = rect(left, quest_top, quest_right, quest_top + target);
            layout.quest_panel = rect(left, layout.quest.b() + gap, left + std::min(width, px(240)),
                std::min(bottom, layout.quest.b() + gap + px(160)));
        }

        // The joystick's top moves down below the quest tracker when it needs the room.
        if (touch)
            layout.joystick = rect(layout.joystick.l(), std::max<int>(layout.joystick.t(),
                (layout.quest.empty() ? layout.buffs.b() : layout.quest.b()) + gap), layout.joystick.r(),
                layout.joystick.b());
        // The open tray keeps the full chat width from the chat's left edge, inside the panel, and grows up from
        // the chat's bottom.
        const int tray_left = std::clamp<int>(layout.chat.l(), left, right - std::min(width, chat_width));
        layout.chat_tray = rect(tray_left, std::max(top, layout.chat.b() - px(200)),
            tray_left + std::min(width, chat_width), layout.chat.b());

        // The minimap card hangs under the party button, above the bottom-right controls when they leave room.
        const int card_top = layout.party_button.b() + small_gap;
        const int card_bottom = cluster_top - gap - card_top >= px(48) ? std::min(card_top + px(160), cluster_top - gap) :
            std::min(card_top + px(160), bottom);
        layout.minimap_card = rect(std::max(left, right - std::min(px(300), width / 2)), card_top, right, card_bottom);

        layout.exp = rect(screen.l(), exp_top, screen.r(), screen.b());
        layout.exp_label = rect(usable.l(), label_top, usable.l() + std::min<int>(usable.width(), text_px(140)), exp_top);
        const int notice_top = std::max<int>(layout.status.b(), layout.party_button.b()) + gap;
        layout.notifications = rect(left + width / 4, notice_top, right - width / 4,
            std::min(notice_top + px(100), action_top - gap));
        return layout;
    }
}
