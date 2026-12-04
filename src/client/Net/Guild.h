#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "owner_social.pb.h"

namespace jrc::guild
{
    // Invites a character on this channel by name: the request sequence, zero when nothing was sent.
    uint64_t invite(const std::string& name);

    // Guild commands: the request sequence, zero when nothing was sent. GuildCommandResult prints a status line
    // and reaches UIGuild::result; the roster itself changes through SocialState.
    uint64_t create(const std::string& name);
    uint64_t answer(int32_t guild_id, bool accept);
    uint64_t leave();
    uint64_t expel(int32_t cid);
    uint64_t set_rank(int32_t cid, int32_t rank);
    // EditGuild and DisbandGuild: the notice is 0-100 bytes and titles 1-12 bytes, without control characters.
    uint64_t set_notice(const std::string& notice);
    uint64_t set_titles(const std::array<std::string, 5>& titles);
    uint64_t set_emblem(const kitty_game_v1_GuildEmblem& emblem);
    uint64_t increase_capacity();
    uint64_t disband();

    // GuildBbsCommand actions within the wire bounds; an accepted GuildBbsResult replaces SocialState::board().
    uint64_t bbs_list(int32_t page);
    uint64_t bbs_read(int32_t thread, int32_t reply_page);
    uint64_t bbs_post(const std::string& title, const std::string& body, int32_t icon, bool notice);
    uint64_t bbs_edit(int32_t thread, const std::string& title, const std::string& body, int32_t icon);
    uint64_t bbs_delete(int32_t thread);
    uint64_t bbs_reply(int32_t thread, const std::string& text);
    uint64_t bbs_delete_reply(int32_t reply, int32_t reply_page);

    // F22 rank rules as the world registry applies them; rank 1 is the leader, 2 a jr. master.
    bool may_invite(const kitty_game_v1_GuildState& guild);
    bool may_leave(const kitty_game_v1_GuildState& guild);
    bool may_expel(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member);
    bool may_set_rank(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member, int32_t rank);
    // The leader and jr. masters edit the notice and post the board notice; the leader alone changes the titles,
    // the emblem and the capacity and disbands.
    bool may_edit_notice(const kitty_game_v1_GuildState& guild);
    bool may_manage(const kitty_game_v1_GuildState& guild);
    // Capacity grows by five up to 200.
    bool may_grow(const kitty_game_v1_GuildState& guild);
    // A thread or reply's author, the leader and jr. masters edit and delete it.
    bool may_moderate(const kitty_game_v1_GuildState& guild, int32_t author_id);

    inline constexpr int32_t MAX_CAPACITY = 200, CAPACITY_STEP = 5;
    // Board text limits the domain applies, in characters.
    inline constexpr size_t TITLE_LIMIT = 12, NOTICE_LIMIT = 100, POST_TITLE_LIMIT = 25, POST_BODY_LIMIT = 600,
        REPLY_LIMIT = 25;
    // Thread icons with art in GuildBBS.img Emoticon/Basic.
    inline constexpr std::array<int32_t, 3> BBS_ICONS{0, 1, 2};
    inline constexpr int32_t BBS_PAGE = 10, BBS_REPLY_PAGE = 64;

    // GuildMark.img emblem parts; step_emblem moves one part by delta, wrapping, after replacing unknown values with
    // the first of each part.
    enum class EmblemPart { BACKGROUND, BACKGROUND_COLOR, MARK, MARK_COLOR };
    kitty_game_v1_GuildEmblem step_emblem(kitty_game_v1_GuildEmblem emblem, EmblemPart part, int delta);
    // The part's position, such as "Animal 3 / 21".
    std::string emblem_label(const kitty_game_v1_GuildEmblem& emblem, EmblemPart part);
    // GuildMark.img Mark families by logo id range (IO/Components/GuildMark.cpp).
    struct MarkFamily { int32_t first, last; const char* name; };
    extern const std::array<MarkFamily, 5> MARK_FAMILIES;
    // The GuildMark.img Mark family of a logo id, or null.
    const char* mark_family(int32_t logo);

    // The guild's title for rank 1-5, else "Rank N".
    std::string rank_title(const kitty_game_v1_GuildState& guild, int32_t rank);
    // One guild on an NPC's ranking board, highest points first.
    struct RankedGuild
    {
        std::string name;
        int32_t points;
        kitty_game_v1_GuildEmblem emblem;
    };
    // The board's guilds in wire order; nameless entries are left out.
    std::vector<RankedGuild> ranking(const kitty_game_v1_GuildRankingShown& shown);

    // The chat line for a GuildNotice, empty for an unknown kind or a missing name (only DISBANDED names nobody).
    std::string notice_text(kitty_game_v1_GuildNoticeKind kind, const std::string& name);
    // Player-facing text for a refused GuildCommandResult.
    std::string refusal_text(kitty_game_v1_GuildOutcome outcome);
}
