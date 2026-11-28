#include "MiniGame.h"

#ifdef KITTY_TYPED_GAME
#include "MiniRoom.h"
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIMiniGame.h"
#include "../IO/UITypes/UINotice.h"
#include "../Util/Misc.h"

namespace jrc::mini_game
{
    using game::TypedField;

    namespace
    {
        constexpr auto OMOK = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_OMOK;
        constexpr auto MATCH_CARDS = kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS;
        constexpr auto TIE = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_TIE;
        constexpr auto UNDO = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNDO;
        // Match Cards sizes: 6, 10 or 15 pairs.
        constexpr uint32_t MATCH_CARD_SIZES = 3;

        std::string str(const char* text) { return text ? text : ""; }

        Seat seat(const kitty_game_v1_MiniGameSeat& wire)
        {
            return {wire.character_id, str(wire.name), wire.record.wins, wire.record.ties, wire.record.losses, wire.score};
        }

        uint64_t send(kitty_game_v1_MiniGameCommand& command) { return TypedField::get().mini_game(command); }

        uint64_t send(pb_size_t tag)
        {
            kitty_game_v1_MiniGameCommand command{};
            command.which_command = tag;
            return send(command);
        }

        bool proposal(kitty_game_v1_MiniGameProposal value) { return value == TIE || value == UNDO; }

        // The create prompts' answer: a trimmed title, the optional password and the kind's piece.
        void open_room(kitty_game_v1_MiniGameKind kind, const std::string& title, const std::string& password,
            uint32_t piece)
        {
            if (!create(kind, string_format::trim(title), password, piece))
                messaging::show_status(Text::RED, "The room could not be opened.");
        }

        UIEnterText::Secret room_password() { return {"Password (optional)", PASSWORD_LIMIT}; }
    }

    Room copy(const kitty_game_v1_MiniGameRoom& wire)
    {
        Room room;
        room.kind = wire.kind;
        room.title = str(wire.title);
        room.locked = wire.password_protected;
        room.guest_ready = wire.guest_ready;
        room.piece = wire.piece;
        if (wire.has_owner) room.owner = seat(wire.owner);
        if (wire.has_guest) room.guest = seat(wire.guest);
        room.turn = wire.turn_id;
        room.proposal = wire.proposal;
        room.proposer = wire.proposer_id;
        if (wire.cells) room.cells.assign(wire.cells->bytes, wire.cells->bytes + wire.cells->size);
        return room;
    }

    const std::optional<Room>& room() { return TypedField::get().mini_game_state(); }
    int32_t self() { return TypedField::get().owner_id(); }
    uint64_t revision() { return TypedField::get().mini_game_revision(); }

    void play(int32_t item_id)
    {
        if (const auto piece = omok_piece(item_id)) prompt_create(*piece);
        else if (item_id == MATCH_CARDS_SET) prompt_match_cards();
    }

    void prompt_create(uint32_t piece)
    {
        UI::get().emplace<UIEnterText>("Omok", "Name your room. A password keeps it private.",
            [piece](const std::string& title, const std::string& password) { open_room(OMOK, title, password, piece); },
            TITLE_LIMIT, room_password(), "Open");
    }

    void prompt_match_cards()
    {
        UI::get().emplace<UIEnterText>("Match Cards", "Name your room and pick the deck. A password keeps it private.",
            [](const std::string& title, const std::string& password, size_t size) {
                open_room(MATCH_CARDS, title, password, static_cast<uint32_t>(size));
            }, TITLE_LIMIT, room_password(), std::vector<std::string>{"6 pairs", "10 pairs", "15 pairs"}, "Open");
    }

    void prompt_password(int32_t owner_id)
    {
        UI::get().emplace<UIEnterText>("Password", "This room is locked. Enter its password to join.",
            [owner_id](const std::string& password) {
                if (!TypedField::get().visit_mini_game(owner_id, password))
                    messaging::show_status(Text::RED, mini_room::REFUSED);
            }, PASSWORD_LIMIT, "Join", UIEnterText::Entry::PASSWORD);
    }

    uint64_t create(kitty_game_v1_MiniGameKind kind, const std::string& title, const std::string& password, uint32_t piece)
    {
        const bool piece_valid = (kind == OMOK && piece < OMOK_SETS) || (kind == MATCH_CARDS && piece < MATCH_CARD_SIZES);
        if (!piece_valid || title.empty() || title.size() > TITLE_LIMIT || password.size() > PASSWORD_LIMIT) return 0;
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_create_tag;
        command.command.create = {kind, const_cast<char*>(title.c_str()),
            password.empty() ? nullptr : const_cast<char*>(password.c_str()), piece};
        return send(command);
    }

    uint64_t leave() { return send(kitty_game_v1_MiniGameCommand_leave_tag); }
    uint64_t expel() { return send(kitty_game_v1_MiniGameCommand_expel_tag); }
    uint64_t start() { return send(kitty_game_v1_MiniGameCommand_start_tag); }
    uint64_t forfeit() { return send(kitty_game_v1_MiniGameCommand_forfeit_tag); }
    uint64_t skip_turn() { return send(kitty_game_v1_MiniGameCommand_skip_turn_tag); }

    uint64_t set_ready(bool ready)
    {
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_set_ready_tag;
        command.command.set_ready.ready = ready;
        return send(command);
    }

    uint64_t place_stone(uint32_t cell)
    {
        if (cell >= OMOK_CELLS) return 0;
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_place_stone_tag;
        command.command.place_stone.cell = cell;
        return send(command);
    }

    uint64_t propose(kitty_game_v1_MiniGameProposal value)
    {
        if (!proposal(value)) return 0;
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_propose_tag;
        command.command.propose.proposal = value;
        return send(command);
    }

    uint64_t answer(kitty_game_v1_MiniGameProposal value, bool accepted)
    {
        if (!proposal(value)) return 0;
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_answer_tag;
        command.command.answer = {value, accepted};
        return send(command);
    }

    uint64_t flip_card(uint32_t slot)
    {
        if (slot >= MATCH_CARD_SLOTS) return 0;
        kitty_game_v1_MiniGameCommand command{};
        command.which_command = kitty_game_v1_MiniGameCommand_flip_card_tag;
        command.command.flip_card.slot = slot;
        return send(command);
    }

    std::string refusal_text(pb_size_t which_command, kitty_game_v1_MiniGameCommandStatus status)
    {
        switch (status) {
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ACCEPTED: return {};
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_DEAD: return "You cannot play while dead.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_NOT_ALLOWED:
            return which_command == kitty_game_v1_MiniGameCommand_create_tag ?
                "You cannot open a game room here." : "That is not allowed here.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ROOM_UNAVAILABLE:
            return "That room is no longer open.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_WRONG_PASSWORD:
            return "The password is incorrect.";
        default:
            break;
        }
        switch (which_command) {
        case kitty_game_v1_MiniGameCommand_create_tag: return "You cannot open a game room now.";
        case kitty_game_v1_MiniGameCommand_leave_tag: return "You cannot leave the room now.";
        case kitty_game_v1_MiniGameCommand_expel_tag: return "There is no opponent to expel.";
        case kitty_game_v1_MiniGameCommand_set_ready_tag: return "You cannot change ready now.";
        case kitty_game_v1_MiniGameCommand_start_tag: return "Your opponent is not ready yet.";
        case kitty_game_v1_MiniGameCommand_place_stone_tag: return "You cannot place a stone there.";
        case kitty_game_v1_MiniGameCommand_flip_card_tag: return "You cannot turn that card over.";
        case kitty_game_v1_MiniGameCommand_propose_tag: return "You cannot ask for that now.";
        case kitty_game_v1_MiniGameCommand_answer_tag: return "That request is no longer open.";
        case kitty_game_v1_MiniGameCommand_forfeit_tag: return "You cannot give up now.";
        case kitty_game_v1_MiniGameCommand_skip_turn_tag: return "The turn could not be passed.";
        default: return "You cannot do that right now.";
        }
    }

    std::string exit_text(kitty_game_v1_MiniGameExit exit)
    {
        switch (exit) {
        case kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_CLOSED: return "The game room was closed.";
        case kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_EXPELLED: return "You were expelled from the game room.";
        default: return "You left the game room.";
        }
    }

    std::string outcome_text(const Room& room, int32_t self, const kitty_game_v1_MiniGameRoundEnded& ended)
    {
        const auto outcome = ended.outcome;
        if (outcome == kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_DRAW) return "The game is a draw.";
        if (outcome != kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_OWNER_WON &&
            outcome != kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_GUEST_WON) return "The game is over.";
        const bool owner_won = outcome == kitty_game_v1_MiniGameRoundOutcome_MINI_GAME_ROUND_OUTCOME_OWNER_WON;
        const bool won = owner_won == (room.owner.id == self);
        const auto* other = room.owner.id == self ? (room.guest ? &*room.guest : nullptr) : &room.owner;
        const std::string name = other && !other->name.empty() ? other->name : "Your opponent";
        if (ended.forfeit) return won ? name + " gave up. You win!" : "You gave up.";
        return won ? "You win!" : "You lose.";
    }

    std::string declined_text(kitty_game_v1_MiniGameProposal value)
    {
        return value == UNDO ? "The take-back request was declined." : "The draw request was declined.";
    }
}

namespace jrc::game
{
    // Game commands carry no operation ID and are never retried; the room events reconcile.
    uint64_t TypedField::mini_game(kitty_game_v1_MiniGameCommand& command)
    {
        if (!active_) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_mini_game_command_tag;
        cmd.body.mini_game_command = command;
        const auto sequence = send(cmd);
        if (sequence) mini_game_[sequence] = command.which_command;
        return sequence;
    }

    // A refusal prints a red status line; the open window also learns the outcome of its own command.
    void TypedField::mini_game_result(uint64_t request, kitty_game_v1_MiniGameCommandStatus status)
    {
        const auto pending = mini_game_.find(request);
        if (pending == mini_game_.end()) return;
        const auto text = mini_game::refusal_text(pending->second, status);
        mini_game_.erase(pending);
        if (!text.empty()) messaging::show_status(Text::RED, text);
        if (auto window = UI::get().get_element<UIMiniGame>()) window->result(request, text);
    }

    // Copies the room and opens the window, or hides it once the player is out; each cause is a status line and
    // reaches the window.
    void TypedField::mini_game_changed(const kitty_game_v1_MiniGameRoomChanged& change)
    {
        if (change.has_room) mini_game_room_ = mini_game::copy(change.room);
        else mini_game_room_.reset();
        ++mini_game_revision_;

        auto window = UI::get().get_element<UIMiniGame>();
        if (!mini_game_room_) {
            mini_game_.clear();
            if (window) window->hide();
        } else if (!(window && window->is_active())) {
            UI::get().emplace<UIMiniGame>();
            window = UI::get().get_element<UIMiniGame>();
        }

        std::string text;
        bool bad = false;
        switch (change.which_change) {
        case kitty_game_v1_MiniGameRoomChanged_exited_tag:
            text = mini_game::exit_text(change.change.exited);
            bad = change.change.exited == kitty_game_v1_MiniGameExit_MINI_GAME_EXIT_EXPELLED;
            break;
        case kitty_game_v1_MiniGameRoomChanged_round_ended_tag:
            if (mini_game_room_) text = mini_game::outcome_text(*mini_game_room_, owner_, change.change.round_ended);
            if (window && mini_game_room_) window->round_ended(text);
            break;
        case kitty_game_v1_MiniGameRoomChanged_declined_tag:
            text = mini_game::declined_text(change.change.declined);
            if (window && mini_game_room_) window->notice(text);
            break;
        default:
            break;
        }
        if (!text.empty()) messaging::show_status(bad ? Text::RED : Text::WHITE, text);
    }

    // A new field snapshot starts with no room.
    void TypedField::mini_game_drop()
    {
        mini_game_.clear();
        mini_game_room_.reset();
        ++mini_game_revision_;
        if (auto window = UI::get().get_element<UIMiniGame>()) window->hide();
    }
}
#endif
