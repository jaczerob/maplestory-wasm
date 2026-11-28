#include "Family.h"

#ifdef KITTY_TYPED_GAME
#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIFamily.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"

namespace jrc::family
{
    using game::TypedField;

    uint64_t create() { return TypedField::get().create_family(); }
    uint64_t invite(const std::string& name) { return TypedField::get().invite_family(name); }
    uint64_t answer(int32_t senior_id, bool accept) { return TypedField::get().answer_family(senior_id, accept); }
    uint64_t leave() { return TypedField::get().leave_family(); }
    uint64_t set_precepts(const std::string& precepts) { return TypedField::get().set_family_precepts(precepts); }

    const kitty_game_v1_FamilyMember* find(const kitty_game_v1_FamilyState& family, int32_t id)
    {
        for (pb_size_t i = 0; id > 0 && i < family.members_count; ++i)
            if (family.members[i].character_id == id) return &family.members[i];
        return nullptr;
    }

    // Kinship comes first, so a leader who is also the senior reads as the senior.
    Relation relation(const kitty_game_v1_FamilyState& family, const kitty_game_v1_FamilyMember& member, int32_t owner)
    {
        const auto* self = find(family, owner);
        const auto* senior = self ? find(family, self->senior_id) : nullptr;
        const auto* junior = find(family, member.senior_id);
        if (member.character_id == owner) return Relation::OWNER;
        if (senior && member.character_id == senior->character_id) return Relation::SENIOR;
        if (senior && member.character_id == senior->senior_id) return Relation::GRAND_SENIOR;
        if (senior && member.senior_id == senior->character_id) return Relation::CO_JUNIOR;
        if (member.senior_id == owner) return Relation::JUNIOR;
        if (junior && junior->senior_id == owner) return Relation::GRAND_JUNIOR;
        if (member.character_id == family.leader_id) return Relation::LEADER;
        return Relation::MEMBER;
    }

    int32_t juniors(const kitty_game_v1_FamilyState& family, int32_t owner)
    {
        int32_t count = 0;
        for (pb_size_t i = 0; owner > 0 && i < family.members_count; ++i) count += family.members[i].senior_id == owner;
        return count;
    }

    bool may_invite(const kitty_game_v1_OwnerFamily& state, int32_t owner)
    {
        return !state.has_family || juniors(state.family, owner) < MAX_JUNIORS;
    }

    bool may_leave(const kitty_game_v1_OwnerFamily& state, int32_t owner)
    {
        return state.has_family && state.family.leader_id != owner;
    }

    bool may_set_precepts(const kitty_game_v1_OwnerFamily& state, int32_t owner)
    {
        return state.has_family && state.family.leader_id == owner;
    }
}

namespace jrc::game
{
    namespace
    {
        std::string str(const char* text) { return text ? text : ""; }

        // The wire takes 1-13 byte names.
        bool valid_name(const std::string& name) { return !name.empty() && name.size() <= family::NAME_LIMIT; }
    }

    uint64_t TypedField::create_family()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_create_family_tag;
        return send_family(cmd, {"Founded your family.", "You already belong to a family."});
    }

    // Results carry no reason, so a refusal lists the domain's junior rules.
    uint64_t TypedField::invite_family(const std::string& name)
    {
        if (!valid_name(name)) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_invite_family_junior_tag;
        cmd.body.invite_family_junior.name = const_cast<char*>(name.c_str());
        return send_family(cmd, {"Invited " + name + " to be your junior.", name +
            " cannot be your junior. Juniors share your map, are above level 10, within 20 levels of you and outside a family."});
    }

    uint64_t TypedField::answer_family(int32_t senior_id, bool accept)
    {
        if (senior_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_answer_family_invite_tag;
        cmd.body.answer_family_invite.senior_id = senior_id;
        cmd.body.answer_family_invite.accept = accept;
        if (!accept)
            return send_family(cmd, {"Declined the family invitation.", "That family invitation is no longer pending."});
        const auto& invite = SocialState::get().family().invite;
        const auto senior = invite.senior_id == senior_id ? str(invite.senior_name) : "";
        return send_family(cmd, {senior.empty() ? "You joined the family." : "You joined " + senior + "'s family.",
            "That family invitation can no longer be accepted."});
    }

    uint64_t TypedField::leave_family()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_leave_family_tag;
        return send_family(cmd, {"You left your senior. Your juniors came with you.", "You cannot leave the family."});
    }

    uint64_t TypedField::set_family_precepts(const std::string& precepts)
    {
        if (precepts.size() > family::PRECEPTS_LIMIT) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_set_family_precepts_tag;
        cmd.body.set_family_precepts.precepts = const_cast<char*>(precepts.c_str());
        return send_family(cmd, {"Updated the family precepts.", "Only the family leader sets the precepts."});
    }

    uint64_t TypedField::send_family(ClientEnvelope& cmd, FamilyCommand texts)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) family_[sequence] = std::move(texts);
        return sequence;
    }

    // Shows a pending command's outcome in the Family window and as a status line, red unless accepted.
    void TypedField::family_result(uint64_t request, kitty_game_v1_FamilyOutcome outcome)
    {
        const auto pending = family_.find(request);
        if (pending == family_.end()) return;
        const bool accepted = outcome == kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_ACCEPTED;
        const auto text = accepted ? pending->second.accepted :
            outcome == kitty_game_v1_FamilyOutcome_FAMILY_OUTCOME_UNAVAILABLE ?
            "The family service is unavailable. The change may still appear later." : pending->second.refused;
        family_.erase(pending);
        if (auto window = UI::get().get_element<UIFamily>()) window->result(text, !accepted);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }

    // Asks once per new invitation (senior); with prompt false it only records the pending one, which the Family
    // window lists.
    void TypedField::family_synced(bool prompt)
    {
        const auto& state = SocialState::get().family();
        const int32_t senior = state.has_invite ? state.invite.senior_id : 0;
        if (senior == family_invite_) return;
        family_invite_ = senior;
        if (!prompt || !senior) return;
        const auto name = str(state.invite.senior_name);
        UI::get().emplace<UIYesNo>((name.empty() ? "Someone" : name) + " invited you to be their junior.",
            [senior](bool yes) {
                const auto request = family::answer(senior, yes);
                if (auto window = UI::get().get_element<UIFamily>()) window->sent(request);
            }, "Join", "Decline", "Family Invitation");
    }
}
#endif
