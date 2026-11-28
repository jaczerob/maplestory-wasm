#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#ifdef KITTY_TYPED_GAME
#include "field_minigame.pb.h"
#endif

namespace jrc::mini_game
{
    // Omok sets 4080000-4080011 open rooms with stone sets (pieces) 0-11.
    inline constexpr int32_t OMOK_SET = 4080000;
    inline constexpr uint32_t OMOK_SETS = 12;
    // The Match Cards set opens rooms of 6, 10 or 15 pairs (pieces 0-2), up to 30 card slots.
    inline constexpr int32_t MATCH_CARDS_SET = 4080100;
    inline constexpr size_t MATCH_CARD_SLOTS = 30;
    // The Omok board is 15x15, row-major: cell = y * 15 + x.
    inline constexpr int OMOK_SIZE = 15;
    inline constexpr size_t OMOK_CELLS = OMOK_SIZE * OMOK_SIZE;
    // Room text bounds the server accepts, in bytes.
    inline constexpr size_t TITLE_LIMIT = 40;
    inline constexpr size_t PASSWORD_LIMIT = 20;
    // Seconds a player has to move before the client passes the turn, as the v83 client sends SKIP.
    inline constexpr int TURN_SECONDS = 30;

    // Game rooms exist on the typed wire only; the v83 build offers no Play action.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;

    // The stone set an Omok set item opens, or nothing for another item.
    constexpr std::optional<uint32_t> omok_piece(int32_t item_id)
    {
        if (item_id < OMOK_SET || item_id >= OMOK_SET + static_cast<int32_t>(OMOK_SETS)) return std::nullopt;
        return static_cast<uint32_t>(item_id - OMOK_SET);
    }

    // An Omok set or the Match Cards set: the Bag's Play action.
    constexpr bool playable(int32_t item_id) { return omok_piece(item_id).has_value() || item_id == MATCH_CARDS_SET; }
    // Opens the create prompt for a playable item; another item does nothing.
    void play(int32_t item_id);

    struct Seat
    {
        int32_t id = 0;
        std::string name;
        int32_t wins = 0, ties = 0, losses = 0;
        // Pairs matched this round; zero for Omok.
        uint32_t score = 0;
    };

    // The player's copy of MiniGameRoom.
    struct Room
    {
        kitty_game_v1_MiniGameKind kind = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_UNSPECIFIED;
        std::string title;
        bool locked = false, guest_ready = false;
        uint32_t piece = 0;
        Seat owner;
        std::optional<Seat> guest;
        // The player to move; zero outside a round.
        int32_t turn = 0;
        kitty_game_v1_MiniGameProposal proposal = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNSPECIFIED;
        int32_t proposer = 0;
        // Omok: 0 empty, 1 owner stone, 2 guest stone. Match Cards: 0 face down, else the face 1-15.
        std::vector<uint8_t> cells;
    };

    Room copy(const kitty_game_v1_MiniGameRoom& room);

    // The room the player sits in, the player's character ID, and a count that grows with every room change.
    const std::optional<Room>& room();
    int32_t self();
    uint64_t revision();

    // Asks for a title and an optional password, then opens an Omok room with that stone set.
    void prompt_create(uint32_t piece);
    // Asks for a title, an optional password and the deck size, then opens a Match Cards room.
    void prompt_match_cards();
    // Asks for a locked room's password, then visits it.
    void prompt_password(int32_t owner_id);

    // MiniGameCommand senders: the request sequence, zero when nothing was sent. MiniGameCommandResult refusals
    // print a red status line and reach UIMiniGame::result; the room itself follows MiniGameRoomChanged.
    uint64_t create(kitty_game_v1_MiniGameKind kind, const std::string& title, const std::string& password,
        uint32_t piece);
    uint64_t leave();
    uint64_t expel();
    uint64_t set_ready(bool ready);
    uint64_t start();
    uint64_t place_stone(uint32_t cell);
    uint64_t flip_card(uint32_t slot);
    uint64_t propose(kitty_game_v1_MiniGameProposal proposal);
    uint64_t answer(kitty_game_v1_MiniGameProposal proposal, bool accepted);
    uint64_t forfeit();
    uint64_t skip_turn();

    // Player-facing texts. which_command is a MiniGameCommand tag; self is the player's character ID.
    std::string refusal_text(pb_size_t which_command, kitty_game_v1_MiniGameCommandStatus status);
    std::string exit_text(kitty_game_v1_MiniGameExit exit);
    std::string outcome_text(const Room& room, int32_t self, const kitty_game_v1_MiniGameRoundEnded& ended);
    std::string declined_text(kitty_game_v1_MiniGameProposal proposal);
#else
    inline constexpr bool SUPPORTED = false;
    constexpr bool playable(int32_t) { return false; }
    inline void play(int32_t) {}
#endif
}
