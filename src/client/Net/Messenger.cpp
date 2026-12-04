#include "Messenger.h"

#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMessenger.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"

namespace jrc::messenger
{
    using game::TypedField;

    uint64_t create() { return TypedField::get().create_messenger(); }
    uint64_t invite(const std::string& name) { return TypedField::get().invite_messenger(name); }
    uint64_t join(int32_t room_id) { return TypedField::get().answer_messenger(room_id, true); }
    uint64_t decline(int32_t room_id) { return TypedField::get().answer_messenger(room_id, false); }
    uint64_t leave() { return TypedField::get().leave_messenger(); }

    void say(const std::string& text)
    {
        if (text.size() <= TEXT_LIMIT) TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_MESSENGER);
    }

    const std::deque<std::string>& lines() { return TypedField::get().messenger_lines(); }
    uint64_t received() { return TypedField::get().messenger_received(); }
}

namespace jrc::game
{
    namespace
    {
        std::string str(const char* text) { return text ? text : ""; }
    }

    uint64_t TypedField::create_messenger()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_create_messenger_room_tag;
        return send_messenger(cmd, {"Opened a messenger room.", "A messenger room could not be opened."});
    }

    // The wire takes 1-13 byte names. Results carry no reason, so a refusal names the invitee only.
    uint64_t TypedField::invite_messenger(const std::string& name)
    {
        if (name.empty() || name.size() > 13) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_invite_to_messenger_tag;
        cmd.body.invite_to_messenger.name = const_cast<char*>(name.c_str());
        return send_messenger(cmd, {"Invited " + name + " to the messenger.", name + " could not be invited."});
    }

    uint64_t TypedField::answer_messenger(int32_t room_id, bool join)
    {
        if (room_id <= 0) return 0;
        ClientEnvelope cmd{};
        if (!join) {
            cmd.which_body = kitty_game_v1_ClientEnvelope_decline_messenger_invite_tag;
            cmd.body.decline_messenger_invite.room_id = room_id;
            return send_messenger(cmd, {"Declined the messenger invitation.",
                "That messenger invitation is no longer pending."});
        }
        cmd.which_body = kitty_game_v1_ClientEnvelope_join_messenger_room_tag;
        cmd.body.join_messenger_room.room_id = room_id;
        return send_messenger(cmd, {"Joined the messenger room.", "That messenger room cannot be joined."});
    }

    uint64_t TypedField::leave_messenger()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_leave_messenger_room_tag;
        return send_messenger(cmd, {"You left the messenger room.", "You are not in a messenger room."});
    }

    uint64_t TypedField::send_messenger(ClientEnvelope& cmd, MessengerCommand texts)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) messenger_[sequence] = std::move(texts);
        return sequence;
    }

    // Shows a pending command's outcome in the Messenger window and as a status line, red for a refusal.
    void TypedField::messenger_result(uint64_t request, bool accepted)
    {
        const auto pending = messenger_.find(request);
        if (pending == messenger_.end()) return;
        const auto text = accepted ? pending->second.accepted : pending->second.refused;
        messenger_.erase(pending);
        if (auto window = UI::get().get_element<UIMessenger>()) window->result(text, !accepted);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }

    // Like v83 MessengerNote mode 5 to the inviter; a nameless decline shows nothing.
    void TypedField::messenger_declined(const kitty_game_v1_MessengerInviteDeclined& declined)
    {
        const auto name = str(declined.character_name);
        if (name.empty()) return;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(name + " declined your messenger invitation.", UIChatbar::WHITE);
    }

    // Keeps the room's last lines; while the window is hidden a line also reaches the chat log.
    void TypedField::messenger_chat(const std::string& sender, const std::string& text)
    {
        messenger_lines_.push_back(sender + ": " + text);
        if (messenger_lines_.size() > messenger::LOG_LIMIT) messenger_lines_.pop_front();
        ++messenger_received_;
        const auto window = UI::get().get_element<UIMessenger>();
        if (window && window->is_active()) return;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline("[Messenger] " + sender + ": " + text, UIChatbar::WHITE);
    }

    // A new room starts an empty log. A new invitation (room and inviter) prompts once with prompt set; a snapshot
    // only records it, and the Messenger window lists it.
    void TypedField::messenger_synced(bool prompt)
    {
        const auto& state = SocialState::get().messenger();
        if (const int32_t room = state.has_room ? state.room.room_id : 0; room != messenger_room_) {
            messenger_room_ = room;
            messenger_lines_.clear();
            ++messenger_received_;
        }
        const auto invite = state.has_invite ? std::make_pair(state.invite.room_id, state.invite.inviter_id) :
            std::make_pair(0, 0);
        if (invite == messenger_invite_) return;
        messenger_invite_ = invite;
        if (!prompt || !invite.first) return;
        const auto inviter = str(state.invite.inviter_name);
        const int32_t room_id = invite.first;
        UI::get().emplace<UIYesNo>((inviter.empty() ? "Someone" : inviter) + " invited you to a messenger room.",
            [room_id](bool yes) {
                if (!yes) {
                    messenger::decline(room_id);
                    return;
                }
                // Joining opens the window, which shows the command's progress and then the room.
                UI::get().emplace<UIMessenger>();
                const auto request = messenger::join(room_id);
                if (auto window = UI::get().get_element<UIMessenger>()) window->sent(request);
            }, "Join", "Decline", "Messenger");
    }
}
