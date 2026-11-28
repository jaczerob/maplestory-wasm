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
#include "../PacketHandler.h"

#include "../../Graphics/Text.h"
#include "../../IO/UITypes/UIChatBar.h"

#include <vector>

namespace jrc
{
    // Chat and notice presentation shared by the v83 handlers and the typed field.
    namespace messaging
    {
        void show_status(Text::Color color, const std::string& message);
        void show_item_gain(int32_t itemid, int32_t qty);
        // The blue "Gained an item" chat line of SHOW_ITEM_GAIN_INCHAT mode 3.
        void show_item_gain_in_chat(int32_t itemid, int32_t qty);
        // Plays a user effect 18 intro scene and schedules the warp at its end.
        void show_intro(const std::string& path);
        void show_meso_gain(int32_t gain);
        void show_exp_gain(bool white, int32_t gain, int32_t bonus);
        // v83 SERVER_MESSAGE types: 4 scrolls the header, 5 and 6 print a white chat line.
        void show_server_message(int8_t type, const std::string& message);
        // Prefixes the speaker's name and shows a balloon when the character is in the field.
        void show_chat(int32_t charid, std::string message, int8_t linetype);
        // v83 MULTI_CHAT modes: 0 buddy, 1 party, 2 guild, 3 alliance.
        void show_multi_chat(int8_t mode, const std::string& name, const std::string& message);
        // Replaces the party roster in the status bar and party window and hides on-map HP bars.
        void show_party(int32_t party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members);
        void clear_party();
        void show_party_leader(int32_t leader_id);
        void show_party_invite(int32_t party_id, const std::string& inviter);
        void show_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp);
        void show_party_line(const std::string& message);
        // Opens the status bar's chat composer with draft typed in.
        void compose_chat(const std::string& draft);
        // The v83 PARTY_OPERATION status line for mode, or empty when the client shows none.
        std::string party_status_message(int8_t mode, const std::string& name);
    }

    // Show a status message.
    // Opcode: SHOW_STATUS_INFO(39)
    class ShowStatusInfoHandler : public PacketHandler
    {
    public:
        void handle(InPacket& recv) const override;
    private:
        void show_status(Text::Color color, const std::string& message) const;
    };


    // Show a server message.
    // Opcode: SERVER_MESSAGE(68)
    class ServerMessageHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };


    // Show another type of server message.
    // Opcode: WEEK_EVENT_MESSAGE(77)
    class WeekEventMessageHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };


    // Show a chat message.
    // CHAT_RECEIVED(162)
    class ChatReceivedHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };

    // Show a multi-chat message (buddy/party/guild/alliance).
    // Opcode: MULTI_CHAT(134)
    class MultiChatReceivedHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };

    // Handle party operations (invite/join/leave/update/etc.).
    // Opcode: PARTY_OPERATION(62)
    class PartyOperationHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };

    // Handle party map/door value updates.
    // Opcode: PARTY_VALUE(91)
    class PartyValueHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };

    // Handle party HP updates.
    // Opcode: UPDATE_PARTYMEMBER_HP(201)
    class UpdatePartyMemberHpHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };


    // Shows the effect of a scroll.
    // Opcode: SCROLL_RESULT(167)
    class ScrollResultHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };


    // Can contain numerous different effects and messages.
    // Opcode: SHOW_ITEM_GAIN_INCHAT(206)
    class ShowItemGainInChatHandler : public PacketHandler
    {
        void handle(InPacket& recv) const override;
    };
}
