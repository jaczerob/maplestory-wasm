#include "Guild.h"

#ifdef KITTY_TYPED_GAME
#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIGuild.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"
#endif

namespace jrc::guild
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    uint64_t invite(const std::string& name) { return TypedField::get().invite_guild(name); }
    uint64_t create(const std::string& name) { return TypedField::get().create_guild(name); }
    uint64_t answer(int32_t guild_id, bool accept) { return TypedField::get().answer_guild(guild_id, accept); }
    uint64_t leave() { return TypedField::get().leave_guild(); }
    uint64_t expel(int32_t cid) { return TypedField::get().expel_guild(cid); }
    uint64_t set_rank(int32_t cid, int32_t rank) { return TypedField::get().rank_guild(cid, rank); }

    bool may_invite(const kitty_game_v1_GuildState& guild) { return guild.rank == 1 || guild.rank == 2; }
    bool may_leave(const kitty_game_v1_GuildState& guild) { return guild.rank > 1; }

    // The leader expels anyone else; a jr. master only ranks 3-5.
    bool may_expel(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member)
    {
        return member.character_id != guild.leader_id && (guild.rank == 1 || (guild.rank == 2 && member.rank > 2));
    }

    // The leader gives ranks 2-5; a jr. master moves ranks 3-5 among 3-5.
    bool may_set_rank(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member, int32_t rank)
    {
        return may_expel(guild, member) && rank != member.rank && rank >= 2 && rank <= 5 && (guild.rank == 1 || rank > 2);
    }

    std::string rank_title(const kitty_game_v1_GuildState& guild, int32_t rank)
    {
        if (rank >= 1 && rank <= static_cast<int32_t>(guild.rank_titles_count))
            if (const char* title = guild.rank_titles[rank - 1]; title && *title) return title;
        return "Rank " + std::to_string(rank);
    }

    std::string refusal_text(kitty_game_v1_GuildOutcome outcome)
    {
        switch (outcome) {
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_IN_GUILD:
            return "You are not in a guild.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ALREADY_IN_GUILD:
            return "You or that character already belong to a guild.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NOT_PERMITTED:
            return "Your guild rank does not allow that.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_TARGET_NOT_FOUND:
            return "That character is not on this channel or in the guild.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_GUILD_FULL:
            return "The guild is full.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NAME_TAKEN:
            return "That guild name is taken.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_NAME_INVALID:
            return "Guild names are 4 to 13 characters.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_INVITE_NOT_FOUND:
            return "That guild invitation is no longer pending.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_CAPACITY_MAXED:
            return "The guild cannot grow any larger.";
        case kitty_game_v1_GuildOutcome_GUILD_OUTCOME_UNAVAILABLE:
            return "Guilds are unavailable right now.";
        default:
            return "The guild could not be changed.";
        }
    }
#else
    uint64_t invite(const std::string&) { return 0; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    namespace
    {
        std::string str(const char* text) { return text ? text : ""; }

        // The wire takes 1-13 byte names.
        bool valid_name(const std::string& name) { return !name.empty() && name.size() <= 13; }

        std::string member_name(int32_t cid)
        {
            const auto& guild = SocialState::get().guild().guild;
            for (pb_size_t i = 0; i < guild.members_count; ++i)
                if (guild.members[i].character_id == cid) return str(guild.members[i].name);
            return "That member";
        }
    }

    uint64_t TypedField::create_guild(const std::string& name)
    {
        if (!valid_name(name)) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_create_guild_tag;
        cmd.body.create_guild.name = const_cast<char*>(name.c_str());
        return send_guild(cmd, "Founded the guild " + name + ".");
    }

    uint64_t TypedField::invite_guild(const std::string& name)
    {
        if (!valid_name(name)) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_invite_to_guild_tag;
        cmd.body.invite_to_guild.name = const_cast<char*>(name.c_str());
        return send_guild(cmd, "Invited " + name + " to the guild.");
    }

    uint64_t TypedField::answer_guild(int32_t guild_id, bool accept)
    {
        if (guild_id <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_answer_guild_invite_tag;
        cmd.body.answer_guild_invite.guild_id = guild_id;
        cmd.body.answer_guild_invite.accept = accept;
        const auto& invite = SocialState::get().guild().invite;
        const auto name = invite.guild_id == guild_id ? str(invite.guild_name) : "";
        return send_guild(cmd, !accept ? "Declined the guild invitation." :
            name.empty() ? "You joined the guild." : "You joined " + name + ".");
    }

    uint64_t TypedField::leave_guild()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_leave_guild_tag;
        return send_guild(cmd, "You left the guild.");
    }

    uint64_t TypedField::expel_guild(int32_t cid)
    {
        if (cid <= 0) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_expel_guild_member_tag;
        cmd.body.expel_guild_member.character_id = cid;
        return send_guild(cmd, "Expelled " + member_name(cid) + " from the guild.");
    }

    // The wire takes ranks 2-5.
    uint64_t TypedField::rank_guild(int32_t cid, int32_t rank)
    {
        if (cid <= 0 || rank < 2 || rank > 5) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_change_guild_member_rank_tag;
        cmd.body.change_guild_member_rank.character_id = cid;
        cmd.body.change_guild_member_rank.rank = rank;
        return send_guild(cmd, member_name(cid) + " is now " + guild::rank_title(SocialState::get().guild().guild, rank) + ".");
    }

    uint64_t TypedField::send_guild(ClientEnvelope& cmd, std::string success)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) guild_[sequence] = std::move(success);
        return sequence;
    }

    // Shows a pending command's outcome in the guild window and as a status line, red for a refusal.
    void TypedField::guild_result(uint64_t request, kitty_game_v1_GuildOutcome outcome)
    {
        const auto pending = guild_.find(request);
        if (pending == guild_.end()) return;
        const bool accepted = outcome == kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ACCEPTED;
        const auto text = accepted ? pending->second : guild::refusal_text(outcome);
        guild_.erase(pending);
        if (auto window = UI::get().get_element<UIGuild>()) window->result(text, !accepted);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }

    // Asks once per new invitation (guild and inviter); with prompt false it only records the pending one,
    // which the Guild window lists.
    void TypedField::guild_invited(bool prompt)
    {
        const auto& owner = SocialState::get().guild();
        const auto invite = owner.has_invite ? std::make_pair(owner.invite.guild_id, owner.invite.inviter_id) :
            std::make_pair(0, 0);
        if (invite == guild_invite_) return;
        guild_invite_ = invite;
        if (!prompt || !invite.first) return;
        const auto inviter = str(owner.invite.inviter_name);
        const int32_t guild_id = invite.first;
        UI::get().emplace<UIYesNo>((inviter.empty() ? "Someone" : inviter) + " invited you to join the guild " +
            str(owner.invite.guild_name) + ".", [guild_id](bool yes) { guild::answer(guild_id, yes); }, "Join",
            "Decline", "Guild Invitation");
    }
}
#endif
