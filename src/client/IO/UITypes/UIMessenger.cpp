#include "UIMessenger.h"

#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Appearance.h"
#include "../../Net/SocialState.h"
#include "../../Util/Misc.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double PLATE = 44;
        // Avatar band above a seat's name, and the log rows it must leave.
        constexpr double PORTRAIT = 72;
        constexpr int PORTRAIT_LOG_LINES = 3;
        constexpr double PAD = 10;
        constexpr double LINE = 16;
        constexpr double NOTE = 20;
        constexpr double FIELD_WIDTH = 200;
        constexpr double FIELD_TEXT = 16;
        // Text layout never finishes wrapping to a width narrower than a glyph.
        constexpr int MIN_TEXT_WIDTH = 40;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string str(const char* text) { return text ? text : ""; }

        PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }

        // A field's whole box takes the press, though its own bounds are one text line.
        Cursor::State field_cursor(Textfield& field, const Rect& box, bool down, Point<int16_t> cursorpos)
        {
            const auto text = field.get_bounds();
            const Point<int16_t> probe = box.contains(cursorpos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
            return field.send_cursor(probe, down);
        }

        void place_field(Textfield& field, const Rect& box, Point<int16_t> parent)
        {
            const int top = box.t() + (box.height() - px(FIELD_TEXT)) / 2;
            const auto text = make_rect(box.l() + px(PAD), box.r() - px(PAD), top, top + px(FIELD_TEXT));
            field.set_bounds(Rect(text.getlt() - parent, text.getrb() - parent));
            field.update(parent);
        }

        void draw_field(const Textfield& field, const Rect& box, const Text& hint, Point<int16_t> parent)
        {
            if (box.empty()) return;
            UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
            if (field.get_state() == Textfield::FOCUSED) UIStyle::draw_outline(box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
            field.draw(parent);
            if (field.get_text().empty() && field.get_state() != Textfield::FOCUSED)
                draw_text_in(hint, make_rect(box.l() + px(PAD), box.r(), box.t(), box.b()), Text::LEFT, UIStyle::TEXT_MUTED);
        }
    }

    UIMessenger::UIMessenger()
        : UIPanel("Messenger"), invite_text(Text::A12M, Text::LEFT, Text::WHITE),
          empty_text(Text::A12M, Text::CENTER, Text::WHITE, "You are not in a messenger room."),
          chat_hint(Text::A12M, Text::LEFT, Text::WHITE, "Message"),
          name_hint(Text::A12M, Text::LEFT, Text::WHITE, "Character name"), note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_OPEN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Open");
        buttons[BT_JOIN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Join");
        buttons[BT_DECLINE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        buttons[BT_INVITE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Invite");
        buttons[BT_LEAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Leave", PanelButton::SECONDARY);
        buttons[BT_SEND] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Send");
        for (size_t i = 0; i < messenger::SEATS; ++i)
        {
            seat_names[i] = Text(Text::A12B, Text::LEFT, Text::WHITE);
            seat_details[i] = Text(Text::A11M, Text::LEFT, Text::WHITE);
        }

        chat_field = Textfield(Text::A12M, Text::LEFT, Text::SLATE, {}, messenger::TEXT_LIMIT);
        name_field = Textfield(Text::A12M, Text::LEFT, Text::SLATE, {}, 13);
        for (auto* field : {&chat_field, &name_field})
        {
            field->set_browser_input(Textfield::BrowserInput::Text);
            field->set_state(Textfield::NORMAL);
        }
        chat_field.set_enter_callback([this](std::string) { say(); });
        name_field.set_enter_callback([this](std::string) { invite(); });

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMessenger::update()
    {
        UIPanel::update();
        chat_field.update(position);
        name_field.update(position);
        if (seen != game::SocialState::get().revision()) sync();
        if (lines_seen != messenger::received()) rebuild_lines();
    }

    // Return without a focused field sends the drafted line, else the drafted invitation.
    void UIMessenger::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN && room && !chat_field.get_text().empty())
            say();
        else if (pressed && !escape && keycode == KeyAction::RETURN && seat_open() && !name_field.get_text().empty())
            invite();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    void UIMessenger::release_focus()
    {
        for (auto* field : {&chat_field, &name_field})
            if (field->get_state() == Textfield::FOCUSED) field->set_state(Textfield::NORMAL);
    }

    void UIMessenger::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release_focus();
    }

    // Hiding keeps the room; Leave ends it.
    void UIMessenger::close()
    {
        release_focus();
        UIPanel::close();
    }

    bool UIMessenger::seat_open() const
    {
        return room && std::any_of(seat_list.begin(), seat_list.end(), [](const Seat& seat) { return seat.name.empty(); });
    }

    void UIMessenger::sync()
    {
        const auto& state = game::SocialState::get().messenger();
        seen = game::SocialState::get().revision();
        const bool was_room = room;
        room = state.has_room;
        seat_list = {};
        for (pb_size_t i = 0; room && i < state.room.members_count; ++i)
        {
            const auto& member = state.room.members[i];
            if (member.position >= 0 && member.position < static_cast<int32_t>(messenger::SEATS))
                seat_list[member.position] = {str(member.name), "Channel " + std::to_string(member.channel_id),
                    member.has_appearance ? std::optional<CharLook>(CharLook(game::look_entry(member.appearance))) :
                    std::nullopt};
        }
        invite_room = !room && state.has_invite ? state.invite.room_id : 0;
        const auto inviter = str(state.invite.inviter_name);
        invite_line = (inviter.empty() ? "Someone" : inviter) + " invited you to a messenger room.";

        if (was_room != room)
        {
            chat_field.change_text("");
            name_field.change_text("");
        }
        if (message.empty())
        {
            const auto open = std::count_if(seat_list.begin(), seat_list.end(), [](const Seat& seat) { return seat.name.empty(); });
            note.change_text(!room ? "" : open == 0 ? "The room is full." :
                std::to_string(open) + (open == 1 ? " seat open" : " seats open"));
        }
        layout_content();
    }

    // Wraps the room's lines to the log and counts those that fit, newest first.
    void UIMessenger::rebuild_lines()
    {
        lines_seen = messenger::received();
        const auto& lines = messenger::lines();
        const auto width = static_cast<uint16_t>(std::max<int>(MIN_TEXT_WIDTH, log.width() - 2 * px(PAD)));
        rows.clear();
        for (const auto& line : lines) rows.emplace_back(Text::A12M, Text::LEFT, Text::WHITE, line, width);
        shown = 0;
        int height = 0;
        for (size_t i = rows.size(); i-- > 0 && height < log.height() - 2 * px(PAD); ++shown)
            height += std::max<int>(px(LINE), rows[i].height());
    }

    void UIMessenger::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP), pad = px(PAD);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const int footer = area.b() - target;

        if (room)
        {
            // Footer: the chat field with Send. Above it: the invite field with Invite, and Leave at the right.
            auto& send = panel_button(buttons.at(BT_SEND));
            send.set_area(rel(make_rect(area.r() - send.natural_width(), area.r(), footer, area.b())));
            chat_box = make_rect(area.l(), area.r() - send.natural_width() - gap, footer, area.b());
            const int row = footer - gap - target;
            auto& invite = panel_button(buttons.at(BT_INVITE));
            const int leave = panel_button(buttons.at(BT_LEAVE)).natural_width();
            const int field = std::max(0, std::min<int>(px(FIELD_WIDTH), area.width() - invite.natural_width() - leave - 2 * gap));
            name_box = seat_open() ? make_rect(area.l(), area.l() + field, row, footer - gap) : Rect();
            invite.set_area(rel(make_rect(area.l() + field + gap, area.l() + field + gap + invite.natural_width(), row,
                footer - gap)));
            PanelButton::place_row({&panel_button(buttons.at(BT_LEAVE))}, rel(make_rect(area.l(), area.r(), row, footer - gap)));
            note_area = make_rect(area.l(), area.r(), row - gap - px(NOTE), row - gap);
            const bool looks = std::any_of(seat_list.begin(), seat_list.end(), [](const Seat& seat) { return seat.look.has_value(); });
            const int spare = note_area.t() - 2 * gap - area.t() - px(PLATE) - px(PORTRAIT);
            const int portrait = looks && spare >= PORTRAIT_LOG_LINES * px(LINE) ? px(PORTRAIT) : 0;
            plates = make_rect(area.l(), area.r(), area.t(), area.t() + portrait + px(PLATE));
            invite_card = {};
            log = make_rect(area.l(), area.r(), plates.b() + gap, note_area.t() - gap);
        }
        else
        {
            // Footer: Open at the left. Above the status line: the pending invitation with Join and Decline.
            auto& open = panel_button(buttons.at(BT_OPEN));
            open.set_area(rel(make_rect(area.l(), area.l() + open.natural_width(), footer, area.b())));
            chat_box = name_box = plates = {};
            note_area = make_rect(area.l(), area.r(), footer - gap - px(NOTE), footer - gap);
            invite_card = invite_room ? make_rect(area.l(), area.r(), area.t(), area.t() + px(PLATE) + 2 * pad) : Rect();
            if (invite_room)
            {
                const int inset = (invite_card.height() - target) / 2;
                const int left = PanelButton::place_row({&panel_button(buttons.at(BT_JOIN)),
                    &panel_button(buttons.at(BT_DECLINE))}, rel(make_rect(invite_card.l() + pad, invite_card.r() - pad,
                    invite_card.t() + inset, invite_card.b() - inset)));
                invite_text.change_text(invite_line);
                fit_text(invite_text, static_cast<int16_t>(std::max(0, left + position.x() - invite_card.l() - 2 * pad)));
            }
            log = make_rect(area.l(), area.r(), invite_room ? invite_card.b() + gap : area.t(), note_area.t() - gap);
        }
        place_field(chat_field, chat_box, position);
        place_field(name_field, name_box, position);

        const auto plate_width = static_cast<int16_t>(std::max(0, seat_rect(0).width() - 2 * pad));
        for (size_t i = 0; i < messenger::SEATS; ++i)
        {
            const bool open = seat_list[i].name.empty();
            seat_names[i].change_text(open ? "Open seat" : seat_list[i].name);
            seat_details[i].change_text(open ? "" : seat_list[i].detail);
            fit_text(seat_names[i], plate_width);
            fit_text(seat_details[i], plate_width);
        }
        rebuild_lines();
        arrange();
    }

    void UIMessenger::arrange()
    {
        buttons.at(BT_OPEN)->set_active(!room);
        buttons.at(BT_JOIN)->set_active(invite_room != 0);
        buttons.at(BT_DECLINE)->set_active(invite_room != 0);
        buttons.at(BT_INVITE)->set_active(seat_open());
        buttons.at(BT_LEAVE)->set_active(room);
        buttons.at(BT_SEND)->set_active(room);
        if (!room) chat_field.set_state(Textfield::NORMAL);
        if (!seat_open()) name_field.set_state(Textfield::NORMAL);
    }

    Rectangle<int16_t> UIMessenger::seat_rect(size_t seat) const
    {
        const int gap = px(GAP), width = (plates.width() - 2 * gap) / static_cast<int>(messenger::SEATS);
        const int left = plates.l() + static_cast<int>(seat) * (width + gap);
        return make_rect(left, left + width, plates.t(), plates.b());
    }

    void UIMessenger::draw_content(float) const
    {
        const int line = px(LINE), pad = px(PAD);
        if (room)
        {
            for (size_t i = 0; i < messenger::SEATS; ++i)
            {
                const auto plate = seat_rect(i);
                const bool open = seat_list[i].name.empty();
                UIStyle::draw_rounded(plate, UIStyle::CARD_RADIUS, open ? UIStyle::WELL : UIStyle::CARD);
                // The name and channel sit in the plate's bottom band, an avatar stands on it.
                const int band = std::min<int>(plate.height(), px(PLATE));
                if (seat_list[i].look && plate.height() > band)
                    seat_list[i].look->draw({plate.get_horizontal().center(), static_cast<int16_t>(plate.b() - band)}, false,
                        Stance::STAND1, Expression::DEFAULT);
                const int y = plate.b() - band + (band - 2 * line) / 2;
                const auto text = make_rect(plate.l() + pad, plate.r() - pad, y, y + line);
                draw_text_in(seat_names[i], open ? make_rect(text.l(), text.r(), plate.t(), plate.b()) : text, Text::LEFT,
                    open ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
                draw_text_in(seat_details[i], make_rect(text.l(), text.r(), y + line, y + 2 * line), Text::LEFT, UIStyle::PARTY);
            }

            // Newest line at the bottom; older rows stack upward and clip at the top, as in the chat tray.
            UIStyle::draw_rounded(log, UIStyle::CARD_RADIUS, UIStyle::WELL);
            int y = log.b() - pad;
            for (size_t i = rows.size(); i-- > rows.size() - shown;)
            {
                y -= std::max<int>(line, rows[i].height());
                rows[i].draw_clipped(DrawArgument(Point<int16_t>(static_cast<int16_t>(log.l() + pad), static_cast<int16_t>(y)),
                    UIStyle::TEXT), {static_cast<int16_t>(log.t() + pad), static_cast<int16_t>(log.b() - pad)});
            }
        }
        else
        {
            if (invite_room)
            {
                UIStyle::draw_rounded(invite_card, UIStyle::CARD_RADIUS, UIStyle::CARD);
                draw_text_in(invite_text, make_rect(invite_card.l() + pad, invite_card.r(), invite_card.t(), invite_card.b()),
                    Text::LEFT, UIStyle::TEXT);
            }
            draw_text_in(empty_text, log, Text::CENTER, UIStyle::TEXT_MUTED);
        }
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
        draw_field(name_field, name_box, name_hint, position);
        draw_field(chat_field, chat_box, chat_hint, position);
    }

    UIElement::CursorResult UIMessenger::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (room)
            if (const auto state = field_cursor(chat_field, chat_box, down, cursorpos); state != Cursor::IDLE)
                return {state, true};
        if (seat_open())
            if (const auto state = field_cursor(name_field, name_box, down, cursorpos); state != Cursor::IDLE)
                return {state, true};
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    Button::State UIMessenger::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        switch (id)
        {
        case BT_OPEN:
            if (!room) sent(messenger::create());
            break;
        case BT_JOIN:
        case BT_DECLINE:
            if (invite_room) sent(id == BT_JOIN ? messenger::join(invite_room) : messenger::decline(invite_room));
            break;
        case BT_INVITE:
            invite();
            break;
        case BT_LEAVE:
            if (room) sent(messenger::leave());
            break;
        case BT_SEND:
            say();
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIMessenger::invite()
    {
        if (!seat_open()) return;
        const auto name = string_format::trim(name_field.get_text());
        if (name.empty()) return refuse("Enter a character name to invite.");
        sent(messenger::invite(name));
        name_field.change_text("");
    }

    // The server echoes the line into the log; text the wire refuses stays in the field with a note.
    void UIMessenger::say()
    {
        if (!room) return;
        const auto text = string_format::trim(chat_field.get_text());
        if (text.empty()) return;
        if (text[0] == '/') return refuse("Messenger lines cannot start with /.");
        messenger::say(text);
        chat_field.change_text("");
    }

    void UIMessenger::sent(uint64_t request)
    {
        if (!request) return refuse("The messenger command could not be sent.");
        waiting = true;
        refused = false;
        message = "Sending...";
        note.change_text(message);
    }

    void UIMessenger::refuse(std::string text)
    {
        waiting = false;
        refused = true;
        message = std::move(text);
        note.change_text(message);
    }

    void UIMessenger::result(const std::string& text, bool refusal)
    {
        waiting = false;
        refused = refusal;
        message = text;
        note.change_text(message);
    }
}
