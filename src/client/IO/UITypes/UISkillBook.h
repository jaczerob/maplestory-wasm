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
#include "../Components/Icon.h"
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"
#include "../Components/QuickslotModel.h"

#include "../../Character/CharStats.h"
#include "../../Character/Job.h"
#include "../../Character/SkillBook.h"
#include "../../Graphics/Text.h"

#include <array>
#include <memory>
#include <vector>

namespace jrc
{
    // Skills window: job tiers in the navigation (unreached tiers locked), the first twelve quickslot cells with
    // their keys and Skill Points in the middle, and Active and Passive skill cards with Equip and Level Up on the
    // right. Spec: docs/mobile-ui/unified-ui.md#windows.
    class UISkillbook : public UIPanel
    {
    public:
        static constexpr Type TYPE = SKILLBOOK;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UISkillbook(const CharStats& stats, const Skillbook& skillbook);

        void update() override;
        void doubleclick(Point<int16_t> cursorpos) override;
        void send_icon(const Icon& icon, Point<int16_t> cursorpos) override;
        void send_scroll(double yoffset) override;

        // Packet entry points: they only mark data stale; assets load in update().
        void update_stat(Maplestat::Id stat, int16_t value);
        void update_skills(int32_t skill_id);

    protected:
        // Level Up and Equip buttons for the visible cards, then the Active and Passive tabs.
        static constexpr uint16_t MAX_ROWS = 16;
        static constexpr uint16_t LEVEL0 = 0;
        static constexpr uint16_t EQUIP0 = MAX_ROWS;
        static constexpr uint16_t TAB_ACTIVE = 2 * MAX_ROWS;
        static constexpr uint16_t TAB_PASSIVE = TAB_ACTIVE + 1;
        static constexpr size_t CELLS = 12;

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        size_t skill_count() const { return rows.size(); }
        int32_t skill_id(size_t index) const { return rows.at(index).id; }
        bool showing_passive() const { return passive; }
        void show_passive(bool passive);
        const PanelList& skill_list() const { return list; }
        // Screen rectangles of a quickslot cell and its unbind badge's target; empty when out of range or unbound.
        Rectangle<int16_t> cell_bounds(size_t cell) const;
        Rectangle<int16_t> unbind_bounds(size_t cell) const;
        // The icon well of a visible card, which starts a drag.
        Rectangle<int16_t> icon_bounds(size_t index) const;

    private:
        struct Row
        {
            explicit Row(int32_t skill_id);

            int32_t id;
            bool passive;
            int32_t data_masterlevel;
            std::unique_ptr<Icon> drag_icon;
        };

        void refresh();
        void sync_buttons();
        void change_job(uint16_t id);
        void change_sp(int16_t value);
        void update_sp_label();
        int16_t get_beginner_sp() const;
        int16_t get_available_sp() const;

        int32_t max_level(const Row& row) const;
        bool usable(const Row& row) const;
        bool can_raise(const Row& row) const;
        void send_spup(size_t index);
        void equip(size_t index);
        void show_skill(int32_t skill_id);
        void clear_tooltip();

        const CharStats& stats;
        const Skillbook& skillbook;
        QuickslotModel quickslots;

        Job job;
        int16_t sp = 0;
        int16_t beginner_sp = 0;

        std::vector<Row> rows;
        PanelList list;
        std::array<Rectangle<int16_t>, CELLS> cells;
        std::array<Text, CELLS> keys;
        Rectangle<int16_t> sp_chip;
        Rectangle<int16_t> right;
        Rectangle<int16_t> strip;
        Text sp_label;
        Text message;
        size_t shown_tab = 0;
        uint64_t drag_press = 0;
        bool passive = false;
        bool stale = true;
    };
}
