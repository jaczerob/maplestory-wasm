#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"

#include "owner_social.pb.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace jrc
{
    // Buddy panel: request cards with Accept and Decline, then buddy cards by group with their channel and
    // Delete on the selected one, a status line, and a footer with the name and group fields and Add.
    // The list and capacity come from game::SocialState; replies to the panel's commands set the status line.
    class UIBuddyList : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::BUDDYLIST;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIBuddyList();

        void update() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void send_scroll(double yoffset) override;
        void toggle_active() override;

        // Presents the reply to a command this panel sent; other requests are ignored.
        void result(uint64_t request, kitty_game_v1_BuddyOutcome outcome);

    protected:
        enum Buttons : uint16_t { BT_ADD, BT_ACCEPT, BT_DECLINE, BT_DELETE };

        // One card: a pending request or a listed buddy.
        struct Row
        {
            int32_t id;
            std::string name, group;
            bool request, online;
            int32_t channel;
        };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const std::vector<Row>& rows() const { return entries; }
        int selected_row() const { return selected; }
        void select_row(int index);
        // The status line as drawn: the last command's state, else the online count.
        const std::string& status() const { return note.get_text(); }
        const std::string& capacity() const { return capacity_text; }
        size_t first_row() const { return scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible card.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> name_rect() const { return name_box; }
        Rectangle<int16_t> group_rect() const { return group_box; }
        void type(const std::string& name, const std::string& group);

    private:
        struct RowView { Text name, detail; };

        void sync();
        void build_views();
        void arrange();
        void add();
        // Records a sent command's success text, or notes that nothing was sent.
        void sent(uint64_t request, std::string success);
        void release_focus();
        std::optional<size_t> find(int32_t id, bool request) const;

        std::vector<Row> entries;
        std::vector<RowView> views;
        // Success text of each command awaiting its reply.
        std::unordered_map<uint64_t, std::string> pending;
        std::string message, capacity_text;
        bool refused = false;
        uint64_t seen = 0;
        PanelScroll scroll;
        Textfield name_field, group_field;
        Text name_hint, group_hint, empty_text, note, header_note;
        Rectangle<int16_t> list, name_box, group_box, note_area;
        size_t visible = 1;
        int selected = -1;
        uint64_t row_press = 0;
    };
}
#endif
