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
