#include "Family.h"

#ifdef KITTY_TYPED_GAME
#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIFamily.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"

#include <chrono>

namespace jrc::family
{
    using game::TypedField;

    uint64_t create() { return TypedField::get().create_family(); }
    uint64_t invite(const std::string& name) { return TypedField::get().invite_family(name); }
    uint64_t answer(int32_t senior_id, bool accept) { return TypedField::get().answer_family(senior_id, accept); }
    uint64_t leave() { return TypedField::get().leave_family(); }
    uint64_t set_precepts(const std::string& precepts) { return TypedField::get().set_family_precepts(precepts); }
    uint64_t use(int32_t id, const std::string& target) { return TypedField::get().use_family_entitlement(id, target); }
    uint64_t answer_summon(int32_t inviter_id, bool accept)
    {
        return TypedField::get().answer_family_summon(inviter_id, accept);
    }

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

    bool used_today(const kitty_game_v1_FamilyState& family, int32_t id)
    {
        for (pb_size_t i = 0; i < family.used_entitlement_ids_count; ++i)
            if (family.used_entitlement_ids[i] == id) return true;
        return false;
    }

    bool may_use(const kitty_game_v1_OwnerFamily& state, int32_t owner, int32_t id)
    {
        const auto* self = state.has_family ? find(state.family, owner) : nullptr;
        return self && id >= 0 && id < static_cast<int32_t>(ENTITLEMENTS.size()) && !used_today(state.family, id) &&
            self->reputation >= ENTITLEMENTS[id].cost;
    }

    std::vector<ActiveRate> active_rates(const kitty_game_v1_OwnerFamily& state, int64_t now)
    {
        std::vector<ActiveRate> rates;
        const auto add = [&](bool has, const kitty_game_v1_FamilyRate& rate, const std::string& kind) {
            if (has && rate.expires_unix_ms > now)
                rates.push_back({kind + " " + std::to_string(rate.rate_percent) + "%", rate.expires_unix_ms});
        };
        add(state.has_family && state.family.has_exp_rate, state.family.exp_rate, "EXP");
        add(state.has_family && state.family.has_drop_rate, state.family.drop_rate, "Drop");
        add(state.has_party_exp_rate, state.party_exp_rate, "Party EXP");
        add(state.has_party_drop_rate, state.party_drop_rate, "Party drop");
        return rates;
    }

    int64_t now_ms()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    }

    std::string summon_text(const kitty_game_v1_FamilySummon& summon)
    {
        const std::string name = summon.inviter_name ? summon.inviter_name : "";
        return (name.empty() ? "A family member" : name) + " summons you to their map.";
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

    // Results carry no reason, so a refusal names the entitlement's rules.
    TypedField::FamilyCommand TypedField::entitlement_texts(int32_t id, const std::string& target)
    {
        const auto& entitlement = family::ENTITLEMENTS[id];
        const std::string name = entitlement.name;
        switch (id)
        {
        case family::REUNION:
            return {"Teleported to " + target + ".", "Could not teleport to " + target +
                ". They must be a family member on this channel, on a map you may enter."};
        case family::SUMMON:
            return {"Asked " + target + " to come to your map. The reputation is spent when they accept.",
                "Could not summon " + target + ". They must be a family member on this channel without a pending summon."};
        case family::BONDING: return {name + " is active.", name + " needs six of your juniors online."};
        case family::PARTY_DROP:
        case family::PARTY_EXP: return {name + " is active.", name + " needs your party on your map."};
        default:
            return {name + " is active.", "Could not use " + name + ". It costs " +
                std::to_string(entitlement.cost) + " reputation once a day."};
        }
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

    uint64_t TypedField::use_family_entitlement(int32_t id, const std::string& target)
    {
        if (id < 0 || id >= static_cast<int32_t>(family::ENTITLEMENTS.size()) ||
            (family::targeted(id) ? !valid_name(target) : !target.empty())) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_use_family_entitlement_tag;
        cmd.body.use_family_entitlement.entitlement_id = id;
        cmd.body.use_family_entitlement.target_name = const_cast<char*>(target.c_str());
        return send_family(cmd, entitlement_texts(id, target));
    }

    uint64_t TypedField::answer_family_summon(int32_t inviter_id, bool accept)
    {
        if (inviter_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_answer_family_summon_tag;
        cmd.body.answer_family_summon.inviter_id = inviter_id;
        cmd.body.answer_family_summon.accept = accept;
        if (!accept) return send_family(cmd, {"Declined the family summon.", "That summon is no longer pending."});
        const auto& state = SocialState::get().family();
        const auto inviter = state.has_summon && state.summon.inviter_id == inviter_id ? str(state.summon.inviter_name) : "";
        return send_family(cmd, {inviter.empty() ? "You answered the summon." : "You went to " + inviter + "'s map.",
            "That summon can no longer be accepted."});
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

    // Tells the senior in the Family window and as a status line, red when declined (the v83 server sends a join result).
    void TypedField::family_answered(const kitty_game_v1_FamilyInviteAnswered& answered)
    {
        const auto name = str(answered.junior_name);
        const auto text = answered.accepted ? name + " joined your family." : name + " declined your family invitation.";
        if (auto window = UI::get().get_element<UIFamily>()) window->result(text, !answered.accepted);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, answered.accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }

    // Asks once per new invitation (senior) and per new summon (inviter); with prompt false it only records the
    // pending ones, which the Family window lists. A summon's question replaces an invitation's in the same sync.
    void TypedField::family_synced(bool prompt)
    {
        const auto& state = SocialState::get().family();
        const int32_t senior = state.has_invite ? state.invite.senior_id : 0;
        const int32_t inviter = state.has_summon ? state.summon.inviter_id : 0;
        const bool invited = senior && senior != family_invite_, summoned = inviter && inviter != family_summon_;
        family_invite_ = senior;
        family_summon_ = inviter;
        if (!prompt) return;
        const auto noted = [](uint64_t request) {
            if (auto window = UI::get().get_element<UIFamily>()) window->sent(request);
        };
        if (invited)
        {
            const auto name = str(state.invite.senior_name);
            UI::get().emplace<UIYesNo>((name.empty() ? "Someone" : name) + " invited you to be their junior.",
                [senior, noted](bool yes) { noted(family::answer(senior, yes)); }, "Join", "Decline", "Family Invitation");
        }
        if (summoned)
            UI::get().emplace<UIYesNo>(family::summon_text(state.summon),
                [inviter, noted](bool yes) { noted(family::answer_summon(inviter, yes)); }, "Go", "Stay", "Family Summon");
    }

    void TypedField::spouse_chat(const std::string& sender, const std::string& text)
    {
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline("[Spouse] " + sender + ": " + text, UIChatbar::WHITE);
    }

    // The server refuses spouse lines while unmarried or while the partner is off this channel.
    void TypedField::spouse_result(kitty_game_v1_ChatOutcome outcome)
    {
        if (outcome != kitty_game_v1_ChatOutcome_CHAT_OUTCOME_REJECTED) return;
        const bool married = SocialState::get().marriage().partner_id > 0;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(married ? "Your spouse is not online on this channel." : "You are not married.",
                UIChatbar::RED);
    }
}
#endif
