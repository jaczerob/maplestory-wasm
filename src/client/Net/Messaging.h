#pragma once

#include "../Graphics/Text.h"
#include "../IO/UITypes/UIChatBar.h"

#include <cstdint>
#include <string>
#include <vector>

namespace jrc
{
    // Presents gameplay notices, chat and party state in the HUD.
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
        // Prefixes the speaker's name and shows a balloon when the character is in the field; balloon_only skips the log.
        void show_chat(int32_t charid, std::string message, int8_t linetype, bool balloon_only = false);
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
}
