//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as published //
// by the Free Software Foundation, either version 3 of the License, or     //
// (at your option) any later version.                                      //
//////////////////////////////////////////////////////////////////////////////
#pragma once
#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace jrc
{
    struct TouchHudLayout
    {
        Rectangle<int16_t> player, exp, movement, attack, jump, loot, talk;
        Rectangle<int16_t> page, potion, chat, menu, map, quest;
        Rectangle<int16_t> chat_tray, drawer, map_panel, quest_panel, notifications;
        std::array<Rectangle<int16_t>, 4> quickslots{};
        int slot_count = 0;

        static TouchHudLayout current();
    };

    inline TouchHudLayout TouchHudLayout::current()
    {
        const auto& usable = Constants::usable_ui();
        const auto pixels = Constants::ui_pixels;
        const int gap = pixels(8);
        const int target = pixels(44);
        const int left = usable.l() + gap;
        const int right = usable.r() - gap;
        const int top = usable.t() + gap;
        const int bottom = usable.b() - gap;
        const int width = right - left;
        const int height = bottom - top;
        const auto rect = [](int x, int y, int w, int h) -> Rectangle<int16_t> {
            if (w <= 0 || h <= 0) return {};
            return {static_cast<int16_t>(x), static_cast<int16_t>(x + w),
                static_cast<int16_t>(y), static_cast<int16_t>(y + h)};
        };

        TouchHudLayout layout;
        if (width < target || height < target) return layout;

        const int tray_width = std::min(width, static_cast<int>(pixels(360)));
        const int tray_height = std::min(height, static_cast<int>(pixels(210)));
        layout.chat_tray = rect(left, bottom - tray_height, tray_width, tray_height);
        const int drawer_width = std::min(width, static_cast<int>(pixels(240)));
        layout.drawer = rect(right - drawer_width, top, drawer_width, height);
        layout.menu = rect(right - target, top, target, target);
        const int map_width = std::min<int>(pixels(126), std::max(target, width / 3));
        const int map_right = layout.menu.l() - gap;
        if (map_right - map_width >= left) layout.map = rect(map_right - map_width, top, map_width, target);

        const int player_width = std::min<int>(pixels(224), width / 2);
        const int player_height = pixels(56);
        if (height >= player_height && player_width >= target)
            layout.player = rect(left, top, player_width, player_height);
        const int quest_top = top + player_height + gap;
        const int quest_width = height >= pixels(265) ? player_width : target;
        if (quest_top + target <= bottom) layout.quest = rect(left, quest_top, quest_width, target);
        const int panel_top = quest_top + target + gap;
        const int panel_width = (width - gap) / 2;
        const int panel_height = std::min<int>(pixels(120), bottom - panel_top);
        layout.quest_panel = rect(left, panel_top, panel_width, panel_height);
        layout.map_panel = rect(right - panel_width, top + target + gap, panel_width,
            std::min<int>(pixels(120), bottom - top - target - gap));
        layout.notifications = rect(left + width / 4, panel_top, width / 2,
            std::min<int>(pixels(100), bottom - panel_top));

        const int exp_height = pixels(5);
        layout.exp = rect(left, bottom - exp_height, width, exp_height);
        const int action_bottom = layout.exp.t() - gap;
        const int attack_size = pixels(64);
        const int jump_size = pixels(56);
        const int pad_size = 3 * target;
        const int action_width = attack_size + jump_size + 2 * target + 3 * gap;
        if (action_bottom - pad_size >= top && width >= pad_size + action_width + target + 2 * gap)
        {
            layout.movement = rect(left, action_bottom - pad_size, pad_size, pad_size);
            layout.attack = rect(right - attack_size, action_bottom - attack_size, attack_size, attack_size);
            layout.jump = rect(layout.attack.l() - gap - jump_size, action_bottom - jump_size, jump_size, jump_size);
            layout.loot = rect(layout.jump.l() - gap - target, action_bottom - target, target, target);
            layout.talk = rect(layout.loot.l() - gap - target, action_bottom - target, target, target);

            const int chat_left = layout.movement.r() + gap;
            const int chat_right = layout.talk.l() - gap;
            const int chat_width = std::min<int>(pixels(84), chat_right - chat_left);
            layout.chat = rect((chat_left + chat_right - chat_width) / 2, action_bottom - target, chat_width, target);

            const int row_bottom = layout.attack.t() - gap;
            const int row_top = row_bottom - target;
            const int pitch = target + gap;
            const int slot_left = right - (3 * pitch - gap);
            if (row_top >= top + target + gap)
            {
                layout.quickslots[0] = rect(slot_left, row_top, target, target);
                layout.quickslots[1] = rect(slot_left + pitch, row_top, target, target);
                layout.potion = rect(right - target, row_top, target, target);
                layout.slot_count = 2;
                const int upper_row = row_top - pitch;
                if (height >= pixels(265) && upper_row >= top + target + gap)
                {
                    layout.quickslots[2] = rect(slot_left, upper_row, target, target);
                    layout.quickslots[3] = rect(slot_left + pitch, upper_row, target, target);
                    layout.slot_count = 4;
                }
                const int page_top = layout.slot_count == 4 ? upper_row : row_top;
                const int page_left = layout.slot_count == 4 ? right - target : slot_left - pitch;
                layout.page = rect(page_left, page_top, target, target);
            }
        }
        else
        {
            layout.chat = rect(left, bottom - target, target, target);
            layout.exp = {};
        }
        return layout;
    }

    struct UIHudLayout
    {
        static constexpr int16_t RIGHT_PANEL_WIDTH = 220;
        static constexpr int16_t PLAYER_WIDTH = 280;
        static constexpr int16_t PLAYER_HEIGHT = 64;
        static constexpr int16_t EXP_HEIGHT = 15;

        void update(int16_t width, int16_t height, int16_t action_width)
        {
            const int16_t screen_right = width;
            const int16_t center = static_cast<int16_t>(width / 2);
            left = 8;
            bottom = static_cast<int16_t>(height - Constants::VIEWYOFFSET - 8);
            exp_width = static_cast<int16_t>(width - 16);
            exp_top = static_cast<int16_t>(bottom - EXP_HEIGHT);
            player_panel = {{left, 8}, {static_cast<int16_t>(left + PLAYER_WIDTH), static_cast<int16_t>(8 + PLAYER_HEIGHT)}};
            quickslots = {{static_cast<int16_t>(center - 99), static_cast<int16_t>(exp_top - 4 - 66)},
                {static_cast<int16_t>(center + 99), static_cast<int16_t>(exp_top - 4)}};
            for (size_t i = 0; i < quickslot_cells.size(); ++i)
            {
                const int16_t x = static_cast<int16_t>(quickslots.l() + i % 6 * 33);
                const int16_t y = static_cast<int16_t>(quickslots.t() + i / 6 * 33);
                quickslot_cells[i] = {{x, y}, {static_cast<int16_t>(x + 30), static_cast<int16_t>(y + 30)}};
            }
            action_left = static_cast<int16_t>(screen_right - 8 - action_width);
            chat_width = std::min<int16_t>(502, std::max<int16_t>(108,
                static_cast<int16_t>(quickslots.l() - left - 16)));
            chat_position = {static_cast<int16_t>(left + chat_width + 10), static_cast<int16_t>(exp_top + 31)};
        }

        Rectangle<int16_t> player_panel;
        Rectangle<int16_t> quickslots;
        std::array<Rectangle<int16_t>, 12> quickslot_cells;
        Point<int16_t> chat_position;
        int16_t left = 0;
        int16_t bottom = 0;
        int16_t exp_top = 0;
        int16_t exp_width = 1;
        int16_t chat_width = 108;
        int16_t action_left = 0;
    };
}
