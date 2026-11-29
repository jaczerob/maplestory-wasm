#pragma once
#ifdef KITTY_TYPED_GAME
#include "owner_social.pb.h"
#include "pb_decode.h"

#include <cstdint>
#include <utility>

namespace jrc::game
{
    // Deep-copies source into the empty destination; false leaves the destination empty.
    bool copy_message(const pb_msgdesc_t* fields, const void* source, void* destination);

    // An owned copy of one nanopb message whose strings and arrays outlive the decoded envelope.
    template <typename T>
    class OwnedMessage
    {
    public:
        explicit OwnedMessage(const pb_msgdesc_t* fields) : fields(fields) {}
        ~OwnedMessage() { pb_release(fields, &value); }
        OwnedMessage(const OwnedMessage&) = delete;
        OwnedMessage& operator=(const OwnedMessage&) = delete;
        // Moving hands over the allocations, so a reset owner (TypedField::clear) frees each copy once.
        OwnedMessage(OwnedMessage&& other) noexcept : fields(other.fields), value(std::exchange(other.value, T{})) {}
        OwnedMessage& operator=(OwnedMessage&& other) noexcept
        {
            if (this != &other) {
                pb_release(fields, &value);
                fields = other.fields;
                value = std::exchange(other.value, T{});
            }
            return *this;
        }

        // Replaces the copy; false keeps the previous one.
        bool assign(const T& source)
        {
            T next{};
            if (!copy_message(fields, &source, &next)) return false;
            pb_release(fields, &value);
            value = next;
            return true;
        }

        void reset()
        {
            pb_release(fields, &value);
            value = T{};
        }

        const T& get() const { return value; }

    private:
        const pb_msgdesc_t* fields;
        T value{};
    };

    // The owner's social sections from FieldSnapshot.owner_social and owner_social_changed. A present section
    // replaces the stored one and an absent one is unchanged. Panels read their section and watch revision().
    class SocialState
    {
    public:
        static SocialState& get();

        // False when a section could not be copied.
        bool apply(const kitty_game_v1_OwnerSocial& social);
        void clear();

        const kitty_game_v1_BuddyList& buddy_list() const { return buddies.get(); }
        const kitty_game_v1_MessengerState& messenger() const { return messenger_state.get(); }
        const kitty_game_v1_OwnerGuild& guild() const { return guild_state.get(); }
        const kitty_game_v1_OwnerTrade& trade() const { return trade_state.get(); }
        const kitty_game_v1_OwnerFamily& family() const { return family_state.get(); }
        const kitty_game_v1_OwnerMarriage& marriage() const { return marriage_state.get(); }
        // Grows on every apply that carries a section and on clear.
        uint64_t revision() const { return changes; }

        // The guild board page of the last accepted GuildBbsResult; a guild section without a guild drops it.
        bool apply_board(const kitty_game_v1_GuildBoard& board);
        const kitty_game_v1_GuildBoard& board() const { return board_state.get(); }
        bool has_board() const { return board_loaded; }
        // Grows on every board apply and drop.
        uint64_t board_revision() const { return board_changes; }

    private:
        OwnedMessage<kitty_game_v1_BuddyList> buddies{kitty_game_v1_BuddyList_fields};
        OwnedMessage<kitty_game_v1_MessengerState> messenger_state{kitty_game_v1_MessengerState_fields};
        OwnedMessage<kitty_game_v1_OwnerGuild> guild_state{kitty_game_v1_OwnerGuild_fields};
        OwnedMessage<kitty_game_v1_OwnerTrade> trade_state{kitty_game_v1_OwnerTrade_fields};
        OwnedMessage<kitty_game_v1_OwnerFamily> family_state{kitty_game_v1_OwnerFamily_fields};
        OwnedMessage<kitty_game_v1_OwnerMarriage> marriage_state{kitty_game_v1_OwnerMarriage_fields};
        OwnedMessage<kitty_game_v1_GuildBoard> board_state{kitty_game_v1_GuildBoard_fields};
        bool board_loaded = false;
        uint64_t changes = 0, board_changes = 0;

        void drop_board();
    };
}
#endif
