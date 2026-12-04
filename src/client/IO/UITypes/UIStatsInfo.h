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
#include "../Components/PanelShell.h"

#include "../../Character/CharStats.h"
#include "../../Graphics/Text.h"

#include <array>
#include <vector>

namespace jrc
{
    class CharLook;

    // Character Stats window: an AP chip in the header (and an Info button that requests the owner's character info
    // on the typed wire), Abilities, Attack, Defense and Other category buttons on the
    // left, the selected category's striped stat table in the middle (+ buttons on the Abilities rows while AP is
    // available), and a character card on the right. Spec: docs/mobile-ui/unified-ui.md#revision-3.
    class UIStatsinfo : public UIPanel
    {
    public:
        static constexpr Type TYPE = STATSINFO;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        // The preview is left out without a look.
        explicit UIStatsinfo(const CharStats& stats, const CharLook* look = nullptr);

        void update_all_stats();
        void update_stat(Maplestat::Id stat);

    protected:
        enum Category : size_t { ABILITIES, ATTACK, DEFENSE, OTHER, NUM_CATEGORIES };
        // BT_INFO, BT_REDEEM and BT_AUTO: the header's Info, Redeem EXP and Auto-Assign buttons.
        enum Buttons : uint16_t { BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK, BT_CATEGORY,
            BT_INFO = BT_CATEGORY + NUM_CATEGORIES, BT_REDEEM, BT_AUTO };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;

        Category category() const { return current; }
        void select_category(Category category);
        // Screen rectangle of a row of the selected category, or empty.
        Rectangle<int16_t> row_bounds(size_t row) const;
        size_t row_count() const { return rows.size(); }
        // The "AP N" chip at the right of the header actions strip.
        Rectangle<int16_t> ap_chip() const;
        Rectangle<int16_t> category_column() const { return nav; }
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

        static const std::array<std::vector<Row>, NUM_CATEGORIES>& categories();

        void update_ap();
        void update_basevstotal(StatLabel label, Maplestat::Id bstat, Equipstat::Id tstat);
        void update_buffed(StatLabel label, Equipstat::Id stat);
        void send_apup(Maplestat::Id stat) const;

        const CharStats& stats;
        const CharLook* look;
        Category current = ABILITIES;

        // Screen geometry set by layout_content.
        std::vector<Rectangle<int16_t>> rows;
        Rectangle<int16_t> nav;
        Rectangle<int16_t> heading;
        Rectangle<int16_t> list;
        Rectangle<int16_t> side;
        bool hasap = false;

        std::array<Text, NUM_CATEGORIES> category_labels;
        std::array<Text, NUMLABELS> names;
        std::array<Text, NUMLABELS> statlabels;
        Text level;
        Text damage;
    };
}
