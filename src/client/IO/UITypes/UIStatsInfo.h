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

    // Character window: a character card on the left (preview, name, level and job, Damage and Fame tiles) and the
    // Base, Attack, Defense and Other stat sections in two columns of white cards on the right, with AP buttons on
    // the base stats. Rows scroll when they do not fit. Spec: docs/mobile-ui/unified-ui.md#windows.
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
        enum Section : size_t { BASE, ATTACK, DEFENSE, OTHER, NUM_SECTIONS };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // First scroll step; each step moves the rows by one row height.
        size_t first_row() const { return scroll.first(); }
        // Screen rectangle of a stat row (Base rows first, then Attack, Defense and Other) while fully in view,
        // or empty.
        Rectangle<int16_t> row_bounds(size_t row) const;
        size_t row_count() const { return rows.size(); }
        // Section card in view, clipped to the stat area; empty when scrolled out.
        Rectangle<int16_t> section_bounds(size_t section) const;
        Rectangle<int16_t> stat_area() const { return list; }
        Rectangle<int16_t> character_card() const { return side; }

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

        // Rows of each section; flat row indices count through them in order.
        static const std::array<std::vector<Row>, NUM_SECTIONS>& sections();
        // How far the rows are scrolled up, in pixels.
        int offset() const { return static_cast<int>(scroll.first()) * step; }

        void layout_rows();
        void update_ap();
        void update_simple(StatLabel label, Maplestat::Id stat);
        void update_basevstotal(StatLabel label, Maplestat::Id bstat, Equipstat::Id tstat);
        void update_buffed(StatLabel label, Equipstat::Id stat);
        void send_apup(Maplestat::Id stat) const;

        const CharStats& stats;
        const CharLook* look;

        // Unscrolled geometry in screen pixels, set by layout_content.
        std::array<Text, NUM_SECTIONS> section_labels;
        std::array<Rectangle<int16_t>, NUM_SECTIONS> cards;
        std::array<Rectangle<int16_t>, NUM_SECTIONS> bands;
        std::vector<Rectangle<int16_t>> rows;
        Rectangle<int16_t> list;
        Rectangle<int16_t> side;
        int16_t step = 1;
        PanelScroll scroll;
        bool hasap = false;

        std::array<Text, NUMLABELS> names;
        std::array<Text, NUMLABELS> statlabels;
        Text level;
        Text damage;
    };
}
