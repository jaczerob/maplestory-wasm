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
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"

#include "../../Character/CharStats.h"
#include "../../Graphics/Text.h"

#include <array>
#include <vector>

namespace jrc
{
    class CharLook;

    // Character window: stat groups on the left, the selected group's rows (with AP buttons on the base stats)
    // in the middle, and the character preview with name, level, job and fame on the right.
    // Spec: docs/mobile-ui/unified-ui.md#windows.
    class UIStatsinfo : public UIPanel
    {
    public:
        static constexpr Type TYPE = STATSINFO;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // The preview is left out without a look.
        explicit UIStatsinfo(const CharStats& stats, const CharLook* look = nullptr);

        void send_scroll(double yoffset) override;

        void update_all_stats();
        void update_stat(Maplestat::Id stat);

    protected:
        enum Buttons : uint16_t { BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK };
        enum Group : size_t { BASE, ATTACK, DEFENSE, OTHER, NUM_GROUPS };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        size_t group() const { return shown; }
        // Out-of-range groups are ignored.
        void show_group(size_t group);
        Rectangle<int16_t> group_bounds(size_t group) const { return groups.at(group); }
        size_t first_row() const { return scroll.first(); }
        // Screen rectangle of the group's row in view, or empty.
        Rectangle<int16_t> row_bounds(size_t row) const;
        Rectangle<int16_t> stat_area() const { return list; }

    private:
        enum StatLabel : size_t
        {
            NAME, JOB, FAME, AP, DAMAGE,
            HP, MP, STR, DEX, INT, LUK,
            WATK, CRIT, MINCRIT, MAXCRIT,
            BDM, IGNOREDEF, RESIST, STANCE,
            WDEF, MDEF, ACCURACY, AVOID,
            SPEED, JUMP, HONOR,
            NUMLABELS
        };

        // A stat row with its AP button, or -1.
        struct Row
        {
            StatLabel stat;
            int button;
        };

        static const std::vector<Row>& group_rows(size_t group);

        void layout_rows();
        void update_ap();
        void update_simple(StatLabel label, Maplestat::Id stat);
        void update_basevstotal(StatLabel label, Maplestat::Id bstat, Equipstat::Id tstat);
        void update_buffed(StatLabel label, Equipstat::Id stat);
        void send_apup(Maplestat::Id stat) const;

        const CharStats& stats;
        const CharLook* look;

        std::array<Text, NUM_GROUPS> group_labels;
        std::array<Rectangle<int16_t>, NUM_GROUPS> groups;
        Rectangle<int16_t> list;
        Rectangle<int16_t> side;
        int16_t row_height = 0;
        PanelScroll scroll;
        size_t shown = BASE;
        bool hasap = false;

        std::array<Text, NUMLABELS> names;
        std::array<Text, NUMLABELS> statlabels;
        Text level;
    };
}
