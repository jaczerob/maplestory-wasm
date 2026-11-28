#include "Buddy.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIBuddyList.h"

namespace jrc::buddy
{
    using game::TypedField;

    uint64_t add(const std::string& name, const std::string& group) { return TypedField::get().add_buddy(name, group); }
    uint64_t accept(int32_t cid) { return TypedField::get().answer_buddy(cid, true); }
    uint64_t decline(int32_t cid) { return TypedField::get().answer_buddy(cid, false); }
    uint64_t remove(int32_t cid) { return TypedField::get().delete_buddy(cid); }
}

namespace jrc::game
{
    // The wire takes 1-13 byte names and 0-16 byte groups.
    uint64_t TypedField::add_buddy(const std::string& name, const std::string& group)
    {
        if (name.empty() || name.size() > 13 || group.size() > 16) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_add_buddy_tag;
        cmd.body.add_buddy.name = const_cast<char*>(name.c_str());
        cmd.body.add_buddy.group = const_cast<char*>(group.c_str());
        return send_buddy(cmd);
    }

    uint64_t TypedField::answer_buddy(int32_t cid, bool accept)
    {
        if (cid <= 0) return 0;
        ClientEnvelope cmd{};
        if (accept) {
            cmd.which_body = kitty_game_v1_ClientEnvelope_accept_buddy_request_tag;
            cmd.body.accept_buddy_request.character_id = cid;
        } else {
            cmd.which_body = kitty_game_v1_ClientEnvelope_decline_buddy_request_tag;
            cmd.body.decline_buddy_request.character_id = cid;
        }
        return send_buddy(cmd);
    }

    uint64_t TypedField::delete_buddy(int32_t cid)
    {
        if (cid <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_delete_buddy_tag;
        cmd.body.delete_buddy.character_id = cid;
        return send_buddy(cmd);
    }

    uint64_t TypedField::send_buddy(ClientEnvelope& cmd)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) buddy_.insert(sequence);
        return sequence;
    }

    // Answers a pending command in the buddy window; replies to other requests are ignored.
    void TypedField::buddy_result(uint64_t request, kitty_game_v1_BuddyOutcome outcome)
    {
        if (!buddy_.erase(request)) return;
        if (auto list = UI::get().get_element<UIBuddyList>()) list->result(request, outcome);
    }
}
#endif
