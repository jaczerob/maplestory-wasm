#include "Guild.h"

#include "SocialState.h"
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIGuild.h"
#include "../IO/UITypes/UIGuildRanking.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIStatusBar.h"

#include <algorithm>
#include <cctype>
#include <vector>

namespace jrc::guild
{
    using game::TypedField;

    uint64_t invite(const std::string& name) { return TypedField::get().invite_guild(name); }
    uint64_t create(const std::string& name) { return TypedField::get().create_guild(name); }
    uint64_t answer(int32_t guild_id, bool accept) { return TypedField::get().answer_guild(guild_id, accept); }
    uint64_t leave() { return TypedField::get().leave_guild(); }
    uint64_t expel(int32_t cid) { return TypedField::get().expel_guild(cid); }
    uint64_t set_rank(int32_t cid, int32_t rank) { return TypedField::get().rank_guild(cid, rank); }

    namespace
    {
        bool bounded(const std::string& text, size_t least, size_t most)
        {
            return text.size() >= least && text.size() <= most;
        }

        // Guild settings are single lines on the wire.
        bool line(const std::string& text, size_t least, size_t most)
        {
            return bounded(text, least, most) &&
                std::none_of(text.begin(), text.end(), [](unsigned char c) { return std::iscntrl(c); });
        }

        bool valid_icon(int32_t icon) { return (icon >= 0 && icon <= 3) || (icon >= 100 && icon <= 106); }

        // Wire bounds of a thread's title and body in UTF-8 bytes.
        bool valid_post(const std::string& title, const std::string& body, int32_t icon)
        {
            return bounded(title, 1, 100) && bounded(body, 1, 2400) && valid_icon(icon);
        }

        uint64_t send_edit(kitty_game_v1_EditGuild& edit, std::string success)
        {
            return TypedField::get().edit_guild(edit, std::move(success));
        }

        uint64_t send_bbs(kitty_game_v1_GuildBbsCommand& command, std::string success, std::string refusal)
        {
            return TypedField::get().guild_bbs(command, std::move(success), std::move(refusal));
        }
    }

    uint64_t set_notice(const std::string& notice)
    {
        if (!line(notice, 0, NOTICE_LIMIT)) return 0;
        kitty_game_v1_EditGuild edit{};
        edit.which_change = kitty_game_v1_EditGuild_notice_tag;
        edit.change.notice = const_cast<char*>(notice.c_str());
        return send_edit(edit, "Updated the guild notice.");
    }

    uint64_t set_titles(const std::array<std::string, 5>& titles)
    {
        std::array<char*, 5> lines{};
        for (size_t i = 0; i < titles.size(); ++i)
        {
            if (!line(titles[i], 1, TITLE_LIMIT)) return 0;
            lines[i] = const_cast<char*>(titles[i].c_str());
        }
        kitty_game_v1_EditGuild edit{};
        edit.which_change = kitty_game_v1_EditGuild_rank_titles_tag;
        edit.change.rank_titles.titles_count = lines.size();
        edit.change.rank_titles.titles = lines.data();
        return send_edit(edit, "Updated the rank titles.");
    }

    uint64_t set_emblem(const kitty_game_v1_GuildEmblem& emblem)
    {
        const auto in = [](int32_t value, int32_t most) { return value >= 0 && value <= most; };
        if (!in(emblem.logo_bg, 0xFFFF) || !in(emblem.logo, 0xFFFF) || !in(emblem.logo_bg_color, 0xFF) ||
            !in(emblem.logo_color, 0xFF))
            return 0;
        kitty_game_v1_EditGuild edit{};
        edit.which_change = kitty_game_v1_EditGuild_emblem_tag;
        edit.change.emblem = emblem;
        return send_edit(edit, "Updated the guild emblem.");
    }

    uint64_t increase_capacity()
    {
        const auto capacity = std::min(MAX_CAPACITY, game::SocialState::get().guild().guild.capacity + CAPACITY_STEP);
        kitty_game_v1_EditGuild edit{};
        edit.which_change = kitty_game_v1_EditGuild_increase_capacity_tag;
        return send_edit(edit, "The guild now holds " + std::to_string(capacity) + " members.");
    }

    uint64_t disband() { return TypedField::get().disband_guild(); }

    uint64_t bbs_list(int32_t page)
    {
        if (page < 0) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_list_tag;
        command.action.list.page_index = page;
        return send_bbs(command, "", "The guild board could not be loaded.");
    }

    uint64_t bbs_read(int32_t thread, int32_t reply_page)
    {
        if (thread < 0 || reply_page < 0) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_read_tag;
        command.action.read = {thread, reply_page};
        return send_bbs(command, "", "That thread could not be opened.");
    }

    uint64_t bbs_post(const std::string& title, const std::string& body, int32_t icon, bool notice)
    {
        if (!valid_post(title, body, icon)) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_post_tag;
        command.action.post = {const_cast<char*>(title.c_str()), const_cast<char*>(body.c_str()), icon, notice};
        return send_bbs(command, notice ? "Posted the notice." : "Posted the thread.", "The thread could not be posted.");
    }

    uint64_t bbs_edit(int32_t thread, const std::string& title, const std::string& body, int32_t icon)
    {
        if (thread < 0 || !valid_post(title, body, icon)) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_edit_tag;
        command.action.edit = {thread, const_cast<char*>(title.c_str()), const_cast<char*>(body.c_str()), icon};
        return send_bbs(command, "Saved the thread.", "The thread could not be saved.");
    }

    uint64_t bbs_delete(int32_t thread)
    {
        if (thread < 0) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_delete_thread_tag;
        command.action.delete_thread.local_thread_id = thread;
        return send_bbs(command, "Deleted the thread.", "The thread could not be deleted.");
    }

    uint64_t bbs_reply(int32_t thread, const std::string& text)
    {
        if (thread < 0 || !bounded(text, 1, 100)) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_reply_tag;
        command.action.reply = {thread, const_cast<char*>(text.c_str())};
        return send_bbs(command, "Posted the reply.", "The reply could not be posted.");
    }

    uint64_t bbs_delete_reply(int32_t reply, int32_t reply_page)
    {
        if (reply <= 0 || reply_page < 0) return 0;
        kitty_game_v1_GuildBbsCommand command{};
        command.which_action = kitty_game_v1_GuildBbsCommand_delete_reply_tag;
        command.action.delete_reply = {reply, reply_page};
        return send_bbs(command, "Deleted the reply.", "The reply could not be deleted.");
    }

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

    bool may_edit_notice(const kitty_game_v1_GuildState& guild) { return guild.rank == 1 || guild.rank == 2; }
    bool may_manage(const kitty_game_v1_GuildState& guild) { return guild.rank == 1; }
    bool may_grow(const kitty_game_v1_GuildState& guild) { return may_manage(guild) && guild.capacity < MAX_CAPACITY; }

    bool may_moderate(const kitty_game_v1_GuildState& guild, int32_t author_id)
    {
        return may_edit_notice(guild) || (author_id > 0 && author_id == TypedField::get().owner());
    }

    namespace
    {
        std::vector<int32_t> ids(int32_t first, int32_t last)
        {
            std::vector<int32_t> all;
            for (int32_t id = first; id <= last; ++id) all.push_back(id);
            return all;
        }

        const std::vector<int32_t>& choices(EmblemPart part)
        {
            static const std::vector<int32_t> backgrounds = ids(1000, 1030), colors = ids(1, 16), marks = [] {
                std::vector<int32_t> all;
                for (const auto& family : MARK_FAMILIES)
                    for (const auto id : ids(family.first, family.last)) all.push_back(id);
                return all;
            }();
            return part == EmblemPart::BACKGROUND ? backgrounds : part == EmblemPart::MARK ? marks : colors;
        }

        int32_t& value(kitty_game_v1_GuildEmblem& emblem, EmblemPart part)
        {
            switch (part)
            {
            case EmblemPart::BACKGROUND: return emblem.logo_bg;
            case EmblemPart::BACKGROUND_COLOR: return emblem.logo_bg_color;
            case EmblemPart::MARK: return emblem.logo;
            default: return emblem.logo_color;
            }
        }

        // The value's index among the part's choices, the first for an unknown value.
        long position(kitty_game_v1_GuildEmblem emblem, EmblemPart part)
        {
            const auto& all = choices(part);
            const auto found = std::find(all.begin(), all.end(), value(emblem, part));
            return found == all.end() ? 0 : static_cast<long>(found - all.begin());
        }
    }

    kitty_game_v1_GuildEmblem step_emblem(kitty_game_v1_GuildEmblem emblem, EmblemPart part, int delta)
    {
        for (const auto each : {EmblemPart::BACKGROUND, EmblemPart::BACKGROUND_COLOR, EmblemPart::MARK, EmblemPart::MARK_COLOR})
            value(emblem, each) = choices(each)[static_cast<size_t>(position(emblem, each))];
        const auto count = static_cast<long>(choices(part).size());
        value(emblem, part) = choices(part)[static_cast<size_t>(((position(emblem, part) + delta) % count + count) % count)];
        return emblem;
    }

    std::string emblem_label(const kitty_game_v1_GuildEmblem& emblem, EmblemPart part)
    {
        if (part == EmblemPart::MARK)
            for (const auto& family : MARK_FAMILIES)
                if (emblem.logo >= family.first && emblem.logo <= family.last)
                    return std::string(family.name) + " " + std::to_string(emblem.logo - family.first + 1) + " / " +
                        std::to_string(family.last - family.first + 1);
        const std::string prefix = part == EmblemPart::BACKGROUND ? "Background " : part == EmblemPart::MARK ? "Mark " :
            "Color ";
        return prefix + std::to_string(position(emblem, part) + 1) + " / " + std::to_string(choices(part).size());
    }

    std::string rank_title(const kitty_game_v1_GuildState& guild, int32_t rank)
    {
        if (rank >= 1 && rank <= static_cast<int32_t>(guild.rank_titles_count))
            if (const char* title = guild.rank_titles[rank - 1]; title && *title) return title;
        return "Rank " + std::to_string(rank);
    }

    std::vector<RankedGuild> ranking(const kitty_game_v1_GuildRankingShown& shown)
    {
        std::vector<RankedGuild> guilds;
        for (pb_size_t i = 0; i < shown.guilds_count; ++i)
        {
            const auto& guild = shown.guilds[i];
            if (guild.name && *guild.name) guilds.push_back({guild.name, guild.points, guild.emblem});
        }
        return guilds;
    }

    std::string notice_text(kitty_game_v1_GuildNoticeKind kind, const std::string& name)
    {
        if (kind == kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_DISBANDED) return "The guild has been disbanded.";
        if (name.empty()) return {};
        switch (kind) {
        case kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_INVITE_DECLINED: return name + " declined your guild invitation.";
        case kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_JOINED: return name + " has joined the guild.";
        case kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_LEFT: return name + " has left the guild.";
        case kitty_game_v1_GuildNoticeKind_GUILD_NOTICE_KIND_EXPELLED: return name + " has been expelled from the guild.";
        default: return {};
        }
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
}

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

    uint64_t TypedField::edit_guild(kitty_game_v1_EditGuild& edit, std::string success)
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_edit_guild_tag;
        cmd.body.edit_guild = edit;
        return send_guild(cmd, std::move(success));
    }

    uint64_t TypedField::disband_guild()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_disband_guild_tag;
        return send_guild(cmd, "Disbanded the guild.");
    }

    uint64_t TypedField::guild_bbs(kitty_game_v1_GuildBbsCommand& command, std::string success, std::string refusal)
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_guild_bbs_command_tag;
        cmd.body.guild_bbs_command = command;
        return send_guild(cmd, std::move(success), std::move(refusal));
    }

    uint64_t TypedField::send_guild(ClientEnvelope& cmd, std::string success, std::string refusal)
    {
        if (!active_) return 0;
        const auto sequence = send(cmd);
        if (sequence) guild_[sequence] = {std::move(success), std::move(refusal)};
        return sequence;
    }

    // Shows a pending command's outcome in the guild window and, unless empty, as a status line, red for a refusal.
    void TypedField::guild_result(uint64_t request, kitty_game_v1_GuildOutcome outcome)
    {
        const auto pending = guild_.find(request);
        if (pending == guild_.end()) return;
        const bool accepted = outcome == kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ACCEPTED;
        const auto& texts = pending->second;
        const auto text = accepted ? texts.accepted : texts.refused.empty() ? guild::refusal_text(outcome) : texts.refused;
        guild_.erase(pending);
        if (auto window = UI::get().get_element<UIGuild>()) window->result(text, !accepted);
        if (text.empty()) return;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }

    // Stores an accepted board page, then presents the outcome like a guild command; an uncopyable page is refused.
    void TypedField::guild_board(uint64_t request, const kitty_game_v1_GuildBbsResult& result)
    {
        if (!guild_.count(request)) return;
        const bool stored = result.accepted && result.has_board && SocialState::get().apply_board(result.board);
        guild_result(request, stored ? kitty_game_v1_GuildOutcome_GUILD_OUTCOME_ACCEPTED :
            kitty_game_v1_GuildOutcome_GUILD_OUTCOME_REJECTED);
    }

    // Mirrors the v83 GUILD_OPERATION 0x37 line: the invited character declined the owner's invitation.
    void TypedField::guild_notice(const kitty_game_v1_GuildNotice& notice)
    {
        const auto text = guild::notice_text(notice.kind, str(notice.character_name));
        if (text.empty()) return;
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::WHITE);
    }

    void TypedField::guild_ranking_shown(const kitty_game_v1_GuildRankingShown& shown)
    {
        UI::get().emplace<UIGuildRanking>(guild::ranking(shown));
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
