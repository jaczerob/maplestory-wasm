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
#include <string>
#include <vector>

namespace jrc
{
    // Stats tab of the Character panel: stat rows, AP buttons, and a detail toggle.
    // The Equipment tab hands over to UIEquipInventory.
    class UIStatsinfo : public UIPanel
    {
    public:
        static constexpr Type TYPE = STATSINFO;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // Tab labels shared by both halves of the Character panel.
        static inline const std::vector<std::string> TABS{"Equipment", "Stats"};

        explicit UIStatsinfo(const CharStats& stats);

        void send_scroll(double yoffset) override;

        void update_all_stats();
        void update_stat(Maplestat::Id stat);

    protected:
        enum Buttons : uint16_t { BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK, BT_DETAIL };

        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        bool detail_shown() const { return showdetail; }
        size_t first_row() const { return scroll.first(); }

    private:
        static constexpr size_t NUMLABELS = 27;
        enum StatLabel
        {
            // Normal
            NAME, JOB, GUILD, FAME, DAMAGE,
            HP, MP, AP, STR, DEX, INT, LUK,
            // Detailed
            ATTACK, CRIT, MINCRIT, MAXCRIT,
            BDM, IGNOREDEF, RESIST, STANCE,
            WDEF, MDEF, ACCURACY, AVOID,
            SPEED, JUMP, HONOR,
            // The detail toggle cell has no value.
            TOGGLE = NUMLABELS
        };

        // One grid cell: a stat with an optional button.
        struct Entry
        {
            StatLabel stat;
            int button;
        };

        struct Placed
        {
            size_t entry;
            Rectangle<int16_t> bounds;
        };

        void update_ap();
        void set_detail(bool visible);
        void update_simple(StatLabel label, Maplestat::Id stat);
        void update_basevstotal(StatLabel label, Maplestat::Id bstat, Equipstat::Id tstat);
        void update_buffed(StatLabel label, Equipstat::Id stat);
        void send_apup(Maplestat::Id stat) const;

        const CharStats& stats;

        std::vector<Entry> entries;
        std::vector<Placed> placed;
        PanelScroll scroll;
        bool showdetail = false;
        bool hasap = false;

        std::array<Text, NUMLABELS> names;
        std::array<Text, NUMLABELS> statlabels;
    };
}
