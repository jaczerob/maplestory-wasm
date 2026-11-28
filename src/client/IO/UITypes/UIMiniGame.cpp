#ifdef KITTY_TYPED_GAME
#include "UIMiniGame.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Handlers/MessagingHandlers.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double PAD = 8;
        constexpr double PLATE = 40;
        constexpr double LINE = 16;
        constexpr double BANNER = 40;
        // The side column keeps at least this width beside the board.
        constexpr double SIDE = 220;

        constexpr auto TIE = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_TIE;
        constexpr auto UNDO = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNDO;
        constexpr auto NO_PROPOSAL = kitty_game_v1_MiniGameProposal_MINI_GAME_PROPOSAL_UNSPECIFIED;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }

        // The game's name and the room's title.
        std::string window_title()
        {
            const auto& room = mini_game::room();
            const std::string game = room && room->kind == kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS ?
                "Match Cards" : "Omok";
            return room && !room->title.empty() ? game + " - " + room->title : game;
        }

        std::string record(const mini_game::Seat& seat)
        {
            return "Wins " + std::to_string(seat.wins) + "  Draws " + std::to_string(seat.ties) + "  Losses " +
                std::to_string(seat.losses);
        }
    }

    UIMiniGame::UIMiniGame()
        : UIPanel(window_title()), ready_text(Text::A11B, Text::LEFT, Text::WHITE, "Ready"),
          state(Text::A12B, Text::LEFT, Text::WHITE), note(Text::A12M, Text::LEFT, Text::WHITE),
          banner(Text::A13B, Text::CENTER, Text::WHITE)
    {
        const std::pair<uint16_t, const char*> labels[] = {{BT_READY, "Ready"}, {BT_START, "Start"},
            {BT_EXPEL, "Expel"}, {BT_DRAW, "Draw"}, {BT_UNDO, "Undo"}, {BT_FORFEIT, "Give Up"}, {BT_ACCEPT, "Accept"},
            {BT_DECLINE, "Decline"}, {BT_LEAVE, "Leave"}};
        for (const auto& [id, label] : labels)
        {
            const bool secondary = id == BT_EXPEL || id == BT_FORFEIT || id == BT_DECLINE || id == BT_LEAVE;
            buttons[id] = std::make_unique<PanelButton>(PanelButton::BUTTON, label,
                secondary ? PanelButton::SECONDARY : PanelButton::PRIMARY);
        }
        for (size_t i = 0; i < 2; ++i)
        {
            names[i] = Text(Text::A12B, Text::LEFT, Text::WHITE);
            records[i] = Text(Text::A11M, Text::LEFT, Text::WHITE);
            scores[i] = Text(Text::A12B, Text::LEFT, Text::WHITE);
        }
        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMiniGame::update()
    {
        UIPanel::update();
        if (seen != mini_game::revision()) sync();
        if (!room || !room->turn) return;
        turn_ms += Constants::TIMESTEP;
        if (my_turn() && !skipped && turn_ms >= mini_game::TURN_SECONDS * 1000)
        {
            // The server has no deadline; the mover's client passes the turn once.
            skipped = true;
            sent(mini_game::skip_turn());
        }
        if (seconds_left() != shown_seconds) refresh_state();
    }

    int UIMiniGame::seconds_left() const
    {
        return std::max(0, mini_game::TURN_SECONDS - turn_ms / 1000);
    }

    bool UIMiniGame::owns() const { return room && room->owner.id == mini_game::self(); }
    bool UIMiniGame::my_turn() const { return room && room->turn && room->turn == mini_game::self(); }
    uint8_t UIMiniGame::my_seat() const { return owns() ? OmokBoard::OWNER : OmokBoard::GUEST; }

    bool UIMiniGame::my_stone() const
    {
        return room && std::find(room->cells.begin(), room->cells.end(), my_seat()) != room->cells.end();
    }

    bool UIMiniGame::match_cards() const
    {
        return room && room->kind == kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS;
    }

    Rectangle<int16_t> UIMiniGame::board_bounds() const { return match_cards() ? deck.bounds() : board.bounds(); }

    bool UIMiniGame::playable(uint32_t cell) const
    {
        if (!my_turn() || pending || cell >= room->cells.size()) return false;
        return match_cards() ? MatchCardBoard::flippable(room->cells, cell) : room->cells[cell] == OmokBoard::EMPTY;
    }

    size_t UIMiniGame::progress() const
    {
        if (match_cards()) return room->owner.score + (room->guest ? room->guest->score : 0);
        return static_cast<size_t>(std::count_if(room->cells.begin(), room->cells.end(),
            [](uint8_t cell) { return cell != OmokBoard::EMPTY; }));
    }

    std::string UIMiniGame::opponent() const
    {
        const auto* other = !room ? nullptr : owns() ? (room->guest ? &*room->guest : nullptr) : &room->owner;
        return other && !other->name.empty() ? other->name : "Your opponent";
    }

    // Copies the room; a new turn restarts the timer, and a new round or opponent clears the last result.
    void UIMiniGame::sync()
    {
        seen = mini_game::revision();
        const auto& current = mini_game::room();
        const int32_t guest_before = room && room->guest ? room->guest->id : 0;
        room = current;
        if (!room) return;
        const int32_t guest_now = room->guest ? room->guest->id : 0;
        if (room->turn || guest_now != guest_before) banner.change_text("");
        if (const std::pair key{room->turn, progress()}; key != turn_key)
        {
            turn_key = key;
            turn_ms = 0;
            skipped = false;
        }
        if (hovered && !playable(*hovered)) hovered.reset();
        layout_content();
    }

    void UIMiniGame::refresh_state()
    {
        shown_seconds = seconds_left();
        std::string text;
        if (!room) {}
        else if (room->turn && room->proposal != NO_PROPOSAL)
        {
            const bool draw = room->proposal == TIE;
            text = room->proposer == mini_game::self() ?
                "Asked " + opponent() + (draw ? " for a draw." : " to take back a move.") :
                opponent() + (draw ? " asks for a draw." : " asks to take back a move.");
        }
        else if (room->turn)
            text = (my_turn() ? std::string("Your turn") : opponent() + "'s turn") + " - " + std::to_string(shown_seconds) + "s";
        else if (!room->guest)
            text = "Waiting for an opponent to join.";
        else if (owns())
            text = room->guest_ready ? opponent() + " is ready. Press Start." : "Waiting for " + opponent() + " to get ready.";
        else
            text = room->guest_ready ? "Waiting for " + opponent() + " to start." : "Press Ready when you are set.";
        state.change_text(text);
        fit_text(state, static_cast<int16_t>(state_area.width()));
    }

    void UIMiniGame::layout_content()
    {
        const auto area = content();
        const int gap = px(GAP), pad = px(PAD);
        const int side = std::min<int>(area.height(), area.width() - px(SIDE) - gap);
        const auto slot = make_rect(area.l(), area.l() + std::max(0, side), area.t(), area.b());
        board.set_area(match_cards() ? Rect{} : slot);
        deck.set_area(match_cards() ? slot : Rect{}, room ? room->cells.size() : 0);
        const int left = board_bounds().empty() ? area.l() : board_bounds().r() + gap;

        plates[0] = make_rect(left, area.r(), area.t(), area.t() + px(PLATE));
        plates[1] = make_rect(left, area.r(), plates[0].b() + gap, plates[0].b() + gap + px(PLATE));
        state_area = make_rect(left, area.r(), plates[1].b() + gap, plates[1].b() + gap + px(LINE));
        note_area = make_rect(left, area.r(), state_area.b(), state_area.b() + px(LINE));
        buttons_area = make_rect(left, area.r(), note_area.b() + gap, area.b());

        const auto marker = px(PLATE) - 2 * pad;
        const auto text_width = static_cast<int16_t>(std::max(0, plates[0].width() - marker - 3 * pad));
        for (size_t i = 0; i < 2; ++i)
        {
            const auto* seat = !room ? nullptr : i == 0 ? &room->owner : room->guest ? &*room->guest : nullptr;
            names[i].change_text(seat ? seat->name : "Open seat");
            records[i].change_text(seat ? record(*seat) : "Waiting for an opponent");
            scores[i].change_text(seat ? std::to_string(seat->score) : "");
            const bool badge = i == 1 && room && room->guest && room->guest_ready && !room->turn;
            fit_text(names[i], static_cast<int16_t>(text_width - (badge ? ready_text.width() + pad : 0)));
            fit_text(records[i], text_width);
        }
        fit_text(note, static_cast<int16_t>(note_area.width()));
        refresh_state();
        arrange();
    }

    // Chooses the seat's actions: an answer to the opponent's request, the round's actions, or the waiting room's.
    void UIMiniGame::arrange()
    {
        rows.clear();
        if (room)
        {
            const bool round = room->turn != 0;
            const bool asked = round && room->proposal != NO_PROPOSAL && room->proposer != mini_game::self();
            const bool omok = room->kind == kitty_game_v1_MiniGameKind_MINI_GAME_KIND_OMOK;
            if (asked) rows = {{BT_ACCEPT, BT_DECLINE}, {BT_LEAVE}};
            else if (round) rows = {omok ? std::vector<uint16_t>{BT_DRAW, BT_UNDO} : std::vector<uint16_t>{BT_DRAW},
                {BT_FORFEIT, BT_LEAVE}};
            else if (owns()) rows = {{BT_START, BT_EXPEL}, {BT_LEAVE}};
            else rows = {{BT_READY}, {BT_LEAVE}};
        }
        for (uint16_t id = 0; id < BT_COUNT; ++id) buttons.at(id)->set_active(false);
        for (const auto& row : rows)
            for (const auto id : row) buttons.at(id)->set_active(true);
        if (!room) return;

        const bool idle = pending == 0, open = room->proposal == NO_PROPOSAL;
        panel_button(buttons.at(BT_READY)).set_label(room->guest_ready ? "Not Ready" : "Ready");
        panel_button(buttons.at(BT_READY)).set_enabled(idle);
        panel_button(buttons.at(BT_START)).set_enabled(idle && room->guest && room->guest_ready);
        panel_button(buttons.at(BT_EXPEL)).set_enabled(idle && room->guest.has_value());
        panel_button(buttons.at(BT_DRAW)).set_enabled(idle && open);
        panel_button(buttons.at(BT_UNDO)).set_enabled(idle && open && my_stone());
        for (const auto id : {BT_FORFEIT, BT_ACCEPT, BT_DECLINE}) panel_button(buttons.at(id)).set_enabled(idle);
        place_rows();
    }

    // Rows fill the side column's width, the last row at the bottom.
    void UIMiniGame::place_rows()
    {
        const int target = px(TARGET), gap = px(GAP);
        int bottom = buttons_area.b();
        for (auto row = rows.rbegin(); row != rows.rend(); ++row)
        {
            std::vector<PanelButton*> placed;
            for (const auto id : *row) placed.push_back(&panel_button(buttons.at(id)));
            const auto screen = make_rect(buttons_area.l(), buttons_area.r(), std::max<int>(buttons_area.t(), bottom - target), bottom);
            PanelButton::place_row(placed, Rect(screen.getlt() - position, screen.getrb() - position), true);
            bottom -= target + gap;
        }
    }

    void UIMiniGame::draw_content(float) const
    {
        if (!room) return;
        const int pad = px(PAD);
        if (match_cards()) deck.draw(room->cells, hovered);
        else board.draw(room->cells, hovered, my_turn() && !pending ? my_seat() : OmokBoard::EMPTY);
        if (!banner.empty() && !board_bounds().empty())
        {
            const auto b = board_bounds();
            const int mid = b.t() + b.height() / 2, half = px(BANNER) / 2;
            const auto card = make_rect(b.l() + pad, b.r() - pad, mid - half, mid + half);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG);
            draw_text_in(banner, card, Text::CENTER, Color::WHITE);
        }

        const int marker = px(PLATE) - 2 * pad, line = px(LINE);
        for (size_t i = 0; i < 2; ++i)
        {
            const auto& plate = plates[i];
            const bool seated = i == 0 || room->guest.has_value();
            const int32_t id = i == 0 ? room->owner.id : seated ? room->guest->id : 0;
            UIStyle::draw_rounded(plate, UIStyle::CARD_RADIUS, seated ? UIStyle::CARD : UIStyle::WELL);
            if (seated && room->turn == id) UIStyle::draw_outline(plate, UIStyle::CARD_RADIUS, 2, UIStyle::STEEL);
            const int top = plate.t() + (plate.height() - marker) / 2;
            const auto mark = make_rect(plate.l() + pad, plate.l() + pad + marker, top, top + marker);
            if (seated && match_cards())
            {
                MatchCardBoard::draw_back(mark);
                draw_text_in(scores[i], mark, Text::CENTER, Color::WHITE);
            }
            else if (seated) OmokBoard::draw_stone(mark, i == 0 ? OmokBoard::OWNER : OmokBoard::GUEST);
            const int text_left = plate.l() + marker + 2 * pad, y = plate.t() + (plate.height() - 2 * line) / 2;
            draw_text_in(names[i], make_rect(text_left, plate.r() - pad, y, y + line), Text::LEFT,
                seated ? UIStyle::TEXT : UIStyle::TEXT_MUTED);
            draw_text_in(records[i], make_rect(text_left, plate.r() - pad, y + line, y + 2 * line), Text::LEFT,
                UIStyle::TEXT_MUTED);
            if (i == 1 && seated && room->guest_ready && !room->turn)
                draw_text_in(ready_text, make_rect(text_left, plate.r() - pad, y, y + line), Text::RIGHT, UIStyle::PARTY);
        }
        draw_text_in(state, state_area, Text::LEFT, UIStyle::TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : UIStyle::TEXT_MUTED);
    }

    // A press on a playable cell places a stone or turns a card, once per press.
    UIElement::CursorResult UIMiniGame::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        const auto cell = match_cards() ? deck.slot_at(cursorpos) : board.cell_at(cursorpos);
        const bool open = cell && playable(*cell);
        hovered = open ? cell : std::nullopt;
        if (!open) return UIPanel::send_window_cursor(down, cursorpos);
        if (down && UI::get().get_cursor_press_id() != board_press)
        {
            board_press = UI::get().get_cursor_press_id();
            sent(match_cards() ? mini_game::flip_card(*cell) : mini_game::place_stone(*cell));
        }
        return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    Button::State UIMiniGame::button_pressed(uint16_t id)
    {
        if (!active || !room) return Button::NORMAL;
        switch (id)
        {
        case BT_READY: sent(mini_game::set_ready(!room->guest_ready)); break;
        case BT_START: sent(mini_game::start()); break;
        case BT_EXPEL: sent(mini_game::expel()); break;
        case BT_DRAW: sent(mini_game::propose(TIE)); break;
        case BT_UNDO: sent(mini_game::propose(UNDO)); break;
        case BT_FORFEIT: sent(mini_game::forfeit()); break;
        case BT_ACCEPT:
        case BT_DECLINE: sent(mini_game::answer(room->proposal, id == BT_ACCEPT)); break;
        case BT_LEAVE: close(); break;
        default: break;
        }
        // A sent command disables the actions; the press must not re-enable this one.
        return buttons.at(id)->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    void UIMiniGame::close()
    {
        if (room && active && !mini_game::leave()) messaging::show_status(Text::RED, "You cannot leave the room now.");
        hide();
    }

    void UIMiniGame::hide()
    {
        pending = 0;
        hovered.reset();
        UIPanel::close();
    }

    void UIMiniGame::sent(uint64_t request)
    {
        if (!request) return refuse("The game command could not be sent.");
        pending = request;
        notice("");
    }

    void UIMiniGame::result(uint64_t request, const std::string& text)
    {
        if (!pending || request != pending) return;
        pending = 0;
        notice(text, !text.empty());
    }

    void UIMiniGame::refuse(std::string text)
    {
        notice(text, true);
    }

    void UIMiniGame::notice(const std::string& text, bool bad)
    {
        refused = bad;
        note.change_text(text);
        fit_text(note, static_cast<int16_t>(note_area.width()));
        arrange();
    }

    void UIMiniGame::round_ended(const std::string& text)
    {
        banner.change_text(text);
        fit_text(banner, static_cast<int16_t>(std::max(0, board_bounds().width() - 4 * px(PAD))));
    }
}
#endif
