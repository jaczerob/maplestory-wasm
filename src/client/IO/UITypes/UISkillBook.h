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
#include "../Components/PanelShell.h"

#include "../../Character/CharStats.h"
#include "../../Character/Job.h"
#include "../../Character/SkillBook.h"
#include "../../Graphics/Text.h"

#include <memory>
#include <string>
#include <vector>

namespace jrc
{
    // Skill book: one tab per job tier and a scrollable list of skills.
    // Drag an icon to a binding, or select a skill and press Assign. "+" spends SP.
    class UISkillbook : public UIPanel
    {
    public:
        static constexpr Type TYPE = SKILLBOOK;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UISkillbook(const CharStats& stats, const Skillbook& skillbook);

        void update() override;
        void doubleclick(Point<int16_t> cursorpos) override;
        void send_scroll(double yoffset) override;

        // Packet entry points: they only mark data stale; assets load in update().
        void update_stat(Maplestat::Id stat, int16_t value);
        void update_skills(int32_t skill_id);

    protected:
        // Spend-SP buttons for the visible rows, then Assign.
        static constexpr uint16_t MAX_ROWS = 16;
        static constexpr uint16_t SPUP0 = 0;
        static constexpr uint16_t ASSIGN = MAX_ROWS;

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        size_t skill_count() const { return rows.size(); }
        int32_t skill_id(size_t index) const { return rows.at(index).id; }
        size_t first_visible() const { return offset; }
        size_t visible_count() const;
        size_t max_offset() const;
        // Screen rectangles of the list row and its icon in a visible slot.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> icon_rect(size_t slot) const;
        // Scrollbar track; empty while the list fits.
        Rectangle<int16_t> track_rect() const { return track; }

    private:
        struct Row
        {
            explicit Row(int32_t skill_id);

            int32_t id;
            bool passive;
            int32_t data_masterlevel;
            std::string full_name;
            std::string full_desc;
            Text name;
            Text level;
            Text desc;
            Texture normal;
            Texture disabled;
            std::unique_ptr<Icon> drag_icon;
        };

        void refresh();
        void layout_list();
        void sync_buttons();
        void change_job(uint16_t id);
        void change_sp(int16_t value);
        void update_sp_label();
        int16_t get_beginner_sp() const;
        int16_t get_available_sp() const;

        bool usable(const Row& row) const;
        bool can_raise(const Row& row) const;
        void send_spup(size_t index);
        void assign_selected();
        void select(const Row& row);
        void show_skill(int32_t skill_id);
        void clear_tooltip();

        bool scrollable() const;
        void scroll_to(size_t new_offset);
        void scroll_to_cursor(int16_t y);
        int row_at(Point<int16_t> cursor) const;
        Rectangle<int16_t> thumb_rect() const;
        const Row* selected_row() const;

        const CharStats& stats;
        const Skillbook& skillbook;

        Job job;
        int16_t sp = 0;
        int16_t beginner_sp = 0;

        std::vector<Row> rows;
        Text sp_label;
        Text message;
        Rectangle<int16_t> list;
        Rectangle<int16_t> track;
        int16_t text_left = 0;
        int16_t text_width = 0;
        size_t offset = 0;
        size_t shown_tab = 0;
        int32_t selected_id = 0;
        uint64_t drag_press = 0;
        bool stale = true;
        bool scrolling = false;
    };
}
