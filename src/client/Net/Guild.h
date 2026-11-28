#pragma once
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "owner_social.pb.h"
#endif

namespace jrc::guild
{
    // Guilds exist on the typed wire only; the v83 build hides the Guild tile and the menu's Guild Invite.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif

    // Invites a character on this channel by name: the request sequence, zero when nothing was sent.
    uint64_t invite(const std::string& name);

#ifdef KITTY_TYPED_GAME
    // Guild commands: the request sequence, zero when nothing was sent. GuildCommandResult prints a status line
    // and reaches UIGuild::result; the roster itself changes through SocialState.
    uint64_t create(const std::string& name);
    uint64_t answer(int32_t guild_id, bool accept);
    uint64_t leave();
    uint64_t expel(int32_t cid);
    uint64_t set_rank(int32_t cid, int32_t rank);

    // F22 rank rules as the world registry applies them; rank 1 is the leader, 2 a jr. master.
    bool may_invite(const kitty_game_v1_GuildState& guild);
    bool may_leave(const kitty_game_v1_GuildState& guild);
    bool may_expel(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member);
    bool may_set_rank(const kitty_game_v1_GuildState& guild, const kitty_game_v1_GuildMember& member, int32_t rank);

    // The guild's title for rank 1-5, else "Rank N".
    std::string rank_title(const kitty_game_v1_GuildState& guild, int32_t rank);
    // Player-facing text for a refused GuildCommandResult.
    std::string refusal_text(kitty_game_v1_GuildOutcome outcome);
#endif
}
