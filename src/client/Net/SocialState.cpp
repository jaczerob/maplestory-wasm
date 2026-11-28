#ifdef KITTY_TYPED_GAME
#include "SocialState.h"

#include "pb_encode.h"

#include <vector>

namespace jrc::game
{
    // Encodes then decodes: nanopb has no deep copy, and pb_decode releases its allocations on failure.
    bool copy_message(const pb_msgdesc_t* fields, const void* source, void* destination)
    {
        size_t size = 0;
        if (!pb_get_encoded_size(&size, fields, source)) return false;
        std::vector<pb_byte_t> bytes(size);
        auto out = pb_ostream_from_buffer(bytes.data(), size);
        if (!pb_encode(&out, fields, source)) return false;
        auto in = pb_istream_from_buffer(bytes.data(), size);
        return pb_decode(&in, fields, destination);
    }

    SocialState& SocialState::get()
    {
        static SocialState state;
        return state;
    }

    bool SocialState::apply(const kitty_game_v1_OwnerSocial& s)
    {
        if (s.has_buddy_list || s.has_messenger || s.has_guild || s.has_trade || s.has_family || s.has_marriage)
            ++changes;
        if (s.has_guild && !s.guild.has_guild) drop_board();
        return (!s.has_buddy_list || buddies.assign(s.buddy_list)) &&
            (!s.has_messenger || messenger_state.assign(s.messenger)) &&
            (!s.has_guild || guild_state.assign(s.guild)) &&
            (!s.has_trade || trade_state.assign(s.trade)) &&
            (!s.has_family || family_state.assign(s.family)) &&
            (!s.has_marriage || marriage_state.assign(s.marriage));
    }

    void SocialState::clear()
    {
        buddies.reset();
        messenger_state.reset();
        guild_state.reset();
        trade_state.reset();
        family_state.reset();
        marriage_state.reset();
        drop_board();
        ++changes;
    }

    bool SocialState::apply_board(const kitty_game_v1_GuildBoard& board)
    {
        if (!board_state.assign(board)) return false;
        board_loaded = true;
        ++board_changes;
        return true;
    }

    void SocialState::drop_board()
    {
        if (!board_loaded) return;
        board_state.reset();
        board_loaded = false;
        ++board_changes;
    }
}
#endif
