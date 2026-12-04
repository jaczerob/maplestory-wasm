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
#include "UIChatBar.h"

#include "../UIElement.h"
#include "../Messages.h"

#include "../../Template/EnumMap.h"

#include <string>
#include <vector>

namespace jrc
{
    // Hosts chat, party state, and status messages.
    class UIStatusbar : public UIElement
    {
    public:
        static constexpr Type TYPE = STATUSBAR;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIStatusbar();

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        bool is_in_range(Point<int16_t> cursorpos) const override;
        bool remove_cursor(bool clicked, Point<int16_t> cursorpos) override;
        CursorResult send_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_scroll(double yoffset) override;

        void send_chatline(const std::string& line, UIChatbar::LineType type);
        // A chat line that shows tooltip while hovered in the history.
        void send_tooltip_line(const std::string& line, UIChatbar::LineType type, const std::string& tooltip);
        void focus_chatfield();
        void compose(const std::string& draft);
        bool is_chat_open() const;
        void dismiss_chat();
        void display_message(Messages::Type line, UIChatbar::LineType type);
        void set_chat_target(UIChatbar::ChatTarget target);
        void cycle_chat_target();
        void set_pending_party_invite(int32_t party_id, const std::string& inviter);
        void clear_pending_party_invite();
        void set_party_state(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members);
        void clear_party_state();
        void set_party_leader(int32_t leader_id);
        void update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp);
        int32_t get_party_id() const;
        int32_t get_party_leader_id() const;
        int32_t get_pending_party_invite_id() const;
        const std::string& get_pending_party_inviter() const;
        const std::vector<UIChatbar::PartyMember>& get_party_members() const;

    private:
        void update_layout();

        static constexpr time_t MESSAGE_COOLDOWN = 1'000;

        EnumMap<Messages::Type, time_t> message_cooldowns;
        UIChatbar chatbar;
    };
}
