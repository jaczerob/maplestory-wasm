#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/MatchCardBoard.h"
#include "../Components/OmokBoard.h"
#include "../Components/PanelShell.h"
#include "../../Net/MiniGame.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    // Game room window: the board beside the two seat plates (stone or pairs matched, name, record, Ready), the
    // room's state with the turn timer, a note for the last command or room notice, and the seat's actions. The room
    // comes from mini_game::room(); TypedField opens and hides the window. Closing it leaves the room. The shell is
    // kind neutral; Omok supplies the stone board and Match Cards the card grid.
    class UIMiniGame : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::MINIGAME;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        UIMiniGame();

        void update() override;

        // Leaves without a command: the room is gone.
        void hide();
        // Notes a sent command, or that nothing was sent.
        void sent(uint64_t request);
        // The reply to the pending command: empty text is accepted, else the refusal. Other requests are ignored.
        void result(uint64_t request, const std::string& text);
        // A room notice, such as a declined request, replaces the note.
        void notice(const std::string& text, bool bad = false);
        // The round's result, shown over the board until the next round starts.
        void round_ended(const std::string& text);

    protected:
        enum Buttons : uint16_t
        {
            BT_READY, BT_START, BT_EXPEL, BT_DRAW, BT_UNDO, BT_FORFEIT, BT_ACCEPT, BT_DECLINE, BT_LEAVE, BT_COUNT
        };

        // Sends LeaveMiniGame while in a room, then hides.
        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // As drawn: the room's state (turn and timer, readiness or a pending request), the note and the result.
        const std::string& state_line() const { return state.get_text(); }
        const std::string& note_line() const { return note.get_text(); }
        const std::string& banner_line() const { return banner.get_text(); }
        bool note_refused() const { return refused; }
        const OmokBoard& omok() const { return board; }
        const MatchCardBoard& cards() const { return deck; }
        // The owner's plate, or the guest's.
        Rectangle<int16_t> seat_rect(bool guest) const { return plates[guest]; }
        uint64_t pending_request() const { return pending; }
        int seconds_left() const;
        // Rows of shown buttons, top to bottom.
        const std::vector<std::vector<uint16_t>>& button_rows() const { return rows; }

    private:
        void sync();
        void refresh_state();
        void arrange();
        void place_rows();
        void refuse(std::string text);
        bool owns() const;
        bool my_turn() const;
        bool my_stone() const;
        bool match_cards() const;
        // The shown board's bounds.
        Rectangle<int16_t> board_bounds() const;
        // A cell the player may play now: an empty point or a card that may be turned.
        bool playable(uint32_t cell) const;
        // Stones placed or pairs matched this round; a change restarts the turn timer.
        size_t progress() const;
        uint8_t my_seat() const;
        // The other seat's name, or "Your opponent".
        std::string opponent() const;

        std::optional<mini_game::Room> room;
        uint64_t seen = 0, pending = 0, board_press = 0;
        // The turn the timer counts for (mover, progress) and its elapsed milliseconds.
        std::pair<int32_t, size_t> turn_key{};
        int turn_ms = 0, shown_seconds = -1;
        bool skipped = false, refused = false;
        std::optional<uint32_t> hovered;
        std::vector<std::vector<uint16_t>> rows;
        OmokBoard board;
        MatchCardBoard deck;
        std::array<Rectangle<int16_t>, 2> plates{};
        std::array<Text, 2> names, records, scores;
        Text ready_text, state, note, banner;
        Rectangle<int16_t> state_area, note_area, buttons_area;
    };
}
#endif
