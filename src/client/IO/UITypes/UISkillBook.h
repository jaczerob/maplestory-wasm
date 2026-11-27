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
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../Components/QuickslotModel.h"

#include "../../Character/CharStats.h"
#include "../../Character/Job.h"
#include "../../Character/SkillBook.h"
#include "../../Graphics/Text.h"

#include <array>
#include <memory>
#include <utility>
#include <vector>

namespace jrc
{
    // Skills window: job tiers in the navigation (unreached tiers locked with their level); the quickslot cells and
    // Skill Points in a middle well (desktop: two rows of six like the action bar; touch: the HUD's attack button
    // and skill arc in miniature, paged); Active and Passive skill cards on the right, with Equip and Level Up.
    // Selecting a card expands it with the description and a current to next level table.
    // Spec: docs/mobile-ui/unified-ui.md#revision-3.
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
        // The expanded card, or -1.
        int expanded() const { return selection; }
        size_t first_card() const { return scroll.first(); }
        // Screen rectangles: the middle well, the Skill Points box, the card list, and on touch the attack outline
        // and the page dots' target.
        Rectangle<int16_t> well_bounds() const { return well; }
        Rectangle<int16_t> sp_bounds() const { return sp_box; }
        Rectangle<int16_t> list_bounds() const { return list; }
        Rectangle<int16_t> attack_bounds() const { return attack; }
        Rectangle<int16_t> dots_bounds() const { return dots; }
        // Cells on screen: 12 on desktop, the HUD arc's count on touch.
        size_t cell_count() const { return shown; }
        // The quickslot a cell shows, or -1.
        int cell_slot(size_t cell) const { return cell < shown ? pages.slot_at(cell) : -1; }
        size_t page_count() const { return pages.page_count(); }
        // A cell and its unbind badge's target; empty when out of range or unbound.
        Rectangle<int16_t> cell_bounds(size_t cell) const;
        Rectangle<int16_t> unbind_bounds(size_t cell) const;
        // A card, empty when scrolled out; its icon tile, which starts a drag.
        Rectangle<int16_t> card_bounds(size_t index) const;
        Rectangle<int16_t> icon_bounds(size_t index) const;
        // Whether a quickslot holds the skill.
        bool equipped(int32_t skill_id) const;
        // Stat table rows of the expanded card: label, current, next.
        size_t stat_rows() const { return detail.stats.size(); }

    private:
        struct Row
        {
            explicit Row(int32_t skill_id);

            int32_t id;
            bool passive;
            int32_t data_masterlevel;
            std::unique_ptr<Icon> drag_icon;
            Texture icon;
            Text name;
            Text level;
            Text max;
        };

        // The expanded card's description, stat table, and level descriptions.
        struct Detail
        {
            Text description;
            std::vector<std::array<Text, 3>> stats;
            // Current level's description in TEXT, the next level's in ORANGE.
            std::vector<std::pair<Text, Color>> levels;
            int16_t height = 0;
        };

        void refresh();
        void build_detail();
        // Well cells: two rows of six, or the touch HUD's attack and arc scaled into area (false when it has none).
        void place_grid(const Rectangle<int16_t>& area);
        bool place_arc(const Rectangle<int16_t>& area);
        // Card rectangles from the first visible card; keeps the scroll extent and buttons in step.
        void place_cards();
        void sync_buttons();
        void select_card(int index);
        int card_at(Point<int16_t> cursorpos) const;
        int16_t card_height(size_t index) const;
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
        void draw_cell(size_t cell, bool round) const;
        void draw_card(size_t index) const;
        void draw_detail(const Rectangle<int16_t>& area) const;

        const CharStats& stats;
        const Skillbook& skillbook;
        QuickslotModel quickslots;
        QuickslotPager pages;

        Job job;
        int16_t sp = 0;
        int16_t beginner_sp = 0;

        std::vector<Row> rows;
        std::vector<Rectangle<int16_t>> cards;
        Detail detail;
        PanelScroll scroll;
        std::array<Rectangle<int16_t>, CELLS> cells;
        size_t shown = CELLS;
        Rectangle<int16_t> attack;
        Rectangle<int16_t> dots;
        Rectangle<int16_t> well;
        Rectangle<int16_t> sp_box;
        Rectangle<int16_t> strip;
        Rectangle<int16_t> list;
        Text sp_label;
        Text sp_value;
        Text equipped_label;
        Text empty_label;
        Text message;
        int16_t header_height = 0;
        int16_t action_width = 0;
        // Narrow cards put the levels on one line with the buttons under them.
        bool stacked = false;
        int selection = -1;
        size_t shown_tab = 0;
        uint64_t drag_press = 0;
        uint64_t card_press = 0;
        uint64_t page_press = 0;
        bool passive = false;
        bool stale = true;
    };
}
