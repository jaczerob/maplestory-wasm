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
#include "../UIElement.h"

#include "../Components/Textfield.h"

#include "../../Graphics/Text.h"

#include <cstdint>
#include <string>
#include <vector>

namespace jrc
{
    struct UnifiedHudLayout;

    // Chat bar (open glyph and the latest line) plus a tray with target tabs, scrollable history, and composer.
    class UIChatbar : public UIElement
    {
    public:
        enum ChatTarget
        {
            CHT_ALL,
            CHT_BUDDY,
            CHT_GUILD,
            CHT_ALLIANCE,
            CHT_PARTY,
            CHT_SQUAD,
            CHT_SPOUSE,
            NUM_TARGETS
        };

        enum LineType
        {
            UNK0,
            WHITE,
            RED,
            BLUE,
            YELLOW
        };

        struct PartyMember
        {
            int32_t id = 0;
            std::string name;
            int32_t job_id = 0;
            int32_t level = 0;
            int32_t channel = -2;
            int32_t map_id = 0;
            int32_t hp = 0;
            int32_t max_hp = 0;
        };

        UIChatbar(Point<int16_t> position);

        void draw(float inter) const override;
        void update() override;
        // Place the preview and tray; the draft, target, history, and scroll position are kept.
        void set_layout(const UnifiedHudLayout& layout);
        bool is_tray_open() const;
        void dismiss_tray();

        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_scroll(double yoffset) override;

        // A line with a tooltip shows it while the pointer rests on the line in the history.
        void send_line(const std::string& line, LineType type, const std::string& tooltip = {});
        void focus_chatfield();
        // Opens the tray with the composer focused on draft, such as a "/w <name> " whisper.
        void compose(const std::string& draft);
        void set_chat_target(ChatTarget target);
        void cycle_chat_target();
        void set_pending_party_invite(int32_t party_id, const std::string& inviter);
        void clear_pending_party_invite();
        void set_party_state(int32_t party_id, int32_t leader_id, const std::vector<PartyMember>& members);
        void clear_party_state();
        void set_party_leader(int32_t leader_id);
        void update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp);
        int32_t get_party_id() const;
        int32_t get_party_leader_id() const;
        int32_t get_pending_party_invite_id() const;
        const std::string& get_pending_party_inviter() const;
        const std::vector<PartyMember>& get_party_members() const;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons : uint16_t
        {
            BT_OPENCHAT,
            BT_CLOSECHAT,
            BT_SEND,
            BT_TAB
        };

        enum class Drag { NONE, HISTORY, THUMB };

        struct Line
        {
            std::string text;
            LineType type;
            std::string tooltip;
        };

        static constexpr int16_t CHATROWHEIGHT = 16;
        // Longest general chat message the v83 server accepts from a non-GM.
        static constexpr size_t CHAT_LIMIT = 127;
        static constexpr size_t NUM_TABS = NUM_TARGETS;

        void set_chat_open(bool open);
        void place_button(uint16_t id, const Rectangle<int16_t>& area);
        void refresh_text();
        // The visible bar: the layout's chat face inside the launcher's hit box.
        Rectangle<int16_t> bar() const;
        // Text area right of the bar's glyph square.
        Rectangle<int16_t> preview_area() const;
        int32_t resolve_party_member_id(const std::string& token) const;
        // Handles /w and /whisper <name> <message>.
        bool handle_whisper_command(const std::string& message);
        // Handles /find <name>.
        bool handle_find_command(const std::string& message);
        bool handle_party_command(const std::string& message);
        void send_chat_message(const std::string& message);
        void send_party_message(const std::string& message);
        uint16_t row_width() const;
        int16_t row_height(size_t index) const;
        // The history line under y, or -1.
        int32_t row_at(int16_t y) const;
        void show_line_tooltip(Point<int16_t> cursorpos) const;
        size_t visible_rows() const;
        Rectangle<int16_t> thumb() const;
        void scroll_to(int32_t newest);
        void drag_to(int16_t y);
        void draw_preview() const;
        void draw_tray() const;

        Textfield chatfield;
        std::vector<Line> lines;
        // Wrapped history rows, rebuilt lazily so packet handlers never lay out text.
        std::vector<Text> rows;
        uint16_t rows_width = 0;
        // The newest line on one row, shortened to the bar.
        Text latest{Text::A12M, Text::LEFT, Text::WHITE};
        size_t preview_lines = 0;
        int16_t preview_width = 0;
        Text tab_labels[NUM_TABS];
        Text send_label{Text::A12B, Text::CENTER, Text::WHITE, "Send"};
        Text empty_label{Text::A12M, Text::LEFT, Text::WHITE, "Chat"};

        bool chatopen = false;
        bool unread = false;
        bool restore_focus = false;
        ChatTarget chattarget = CHT_ALL;
        int32_t party_id = -1;
        int32_t party_leader_id = -1;
        int32_t pending_party_invite_id = -1;
        std::string pending_party_inviter;
        std::vector<PartyMember> party_members;

        std::vector<std::string> lastentered;
        size_t lastpos = 0;

        // Index of the newest line shown at the bottom of the history.
        int32_t newest = -1;
        Drag drag = Drag::NONE;
        int16_t drag_origin_y = 0;
        int32_t drag_origin_newest = 0;
        uint64_t seen_press = 0;
        double scroll_remainder = 0;

        Rectangle<int16_t> launcher;
        Rectangle<int16_t> face;
        Rectangle<int16_t> tray;
        Rectangle<int16_t> field;
        Rectangle<int16_t> history;
        Rectangle<int16_t> scrollbar;
        Rectangle<int16_t> tabs[NUM_TABS];
        Rectangle<int16_t> close_area;
        Rectangle<int16_t> send_area;
    };
}
