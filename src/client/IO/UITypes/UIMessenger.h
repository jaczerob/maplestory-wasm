#pragma once
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"
#include "../../Character/Look/CharLook.h"
#include "../../Net/Messenger.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Messenger panel. In a room: three seat plates (avatar, name and channel, or an open seat; avatars only where the
    // room has looks and the window is tall enough), the room's chat lines,
    // a status line, the invite field with Invite while a seat is open, Leave, and the chat field with Send.
    // Outside one: the pending invitation with Join and Decline, and Open. State comes from game::SocialState
    // and messenger::lines(); command results set the status line.
    class UIMessenger : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::MESSENGER;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIMessenger();

        void update() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void toggle_active() override;

        // Notes a sent command, or that nothing was sent.
        void sent(uint64_t request);
        // Presents a messenger command's outcome text.
        void result(const std::string& text, bool refused);

    protected:
        enum Buttons : uint16_t { BT_OPEN, BT_JOIN, BT_DECLINE, BT_INVITE, BT_LEAVE, BT_SEND };

        // One seat; an empty name is an open seat. look is the member's avatar when the room carries one.
        struct Seat { std::string name, detail; std::optional<CharLook> look; };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;

        bool in_room() const { return room; }
        bool invited() const { return invite_room != 0; }
        const std::array<Seat, messenger::SEATS>& seats() const { return seat_list; }
        // The status line as drawn: the last command's state, else the open seats.
        const std::string& status() const { return note.get_text(); }
        // Chat lines drawn, oldest first.
        size_t shown_lines() const { return shown; }
        Rectangle<int16_t> seat_rect(size_t seat) const;
        Rectangle<int16_t> log_rect() const { return log; }
        Rectangle<int16_t> chat_rect() const { return chat_box; }
        Rectangle<int16_t> name_rect() const { return name_box; }
        void type_chat(const std::string& text) { chat_field.change_text(text); }
        void type_name(const std::string& text) { name_field.change_text(text); }

    private:
        void sync();
        void rebuild_lines();
        void arrange();
        void invite();
        void say();
        void refuse(std::string text);
        void release_focus();
        bool seat_open() const;

        std::array<Seat, messenger::SEATS> seat_list;
        std::array<Text, messenger::SEATS> seat_names, seat_details;
        std::vector<Text> rows;
        std::string message, invite_line;
        bool room = false, refused = false, waiting = false;
        int32_t invite_room = 0;
        uint64_t seen = 0, lines_seen = 0;
        size_t shown = 0;
        Textfield chat_field, name_field;
        Text invite_text, empty_text, chat_hint, name_hint, note;
        Rectangle<int16_t> plates, invite_card, log, chat_box, name_box, note_area;
    };
}
