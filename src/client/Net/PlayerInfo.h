#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#ifdef KITTY_TYPED_GAME
#include "field_player_info.pb.h"
#endif

namespace jrc::player_info
{
    // Character inspection and fame exist on the typed wire only; the v83 build has no player menu.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif

    // Owned copy of a public CharacterInfo; the decoded strings and arrays end with their envelope.
    struct Profile
    {
        struct Pet { uint32_t item_id = 0; std::string name; uint32_t level = 0; int32_t tameness = 0; uint32_t fullness = 0; };
        struct Mount { uint32_t item_id = 0, level = 0, exp = 0, tiredness = 0; };
        // cover_mob is set only when the server resolved the cover card's monster.
        struct Book { uint32_t level = 0, normal = 0, special = 0, total = 0, cover_card = 0; std::optional<uint32_t> cover_mob; };
        struct Item { uint32_t item_id = 0; int32_t slot = 0; bool cash = false; };

        int32_t character_id = 0;
        std::string name, guild, alliance;
        uint32_t level = 0, job_id = 0, medal = 0;
        int32_t fame = 0;
        std::vector<Pet> pets;
        std::optional<Mount> mount;
        bool wish_list_available = false;
        std::vector<uint32_t> wish_list, medal_quests;
        std::optional<Book> book;
        std::vector<Item> equips;
    };

    // Requests a same-field character's profile; false when nothing was sent.
    bool request(int32_t character_id);
    // Requests the owner's own profile; false when nothing was sent.
    bool request_self();
    // Raises or drops a same-field character's fame; false when nothing was sent or one is pending.
    bool give_fame(int32_t character_id, bool raise);

#ifdef KITTY_TYPED_GAME
    // Player-facing text for a FameResult.
    std::string fame_text(const kitty_game_v1_FameResult& result);
    Profile profile(const kitty_game_v1_CharacterInfo& info);
#endif
}
