#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../Components/Textfield.h"

#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Guild panel. In a guild: the name and notice, member cards with rank title, level and channel, the member
    // count over the capacity in the header, Promote, Demote and Expel on the selected member as the viewer's rank
    // allows, and a footer with Invite (leader and jr. master) and Leave (not the leader). Outside one: the pending
    // invitation with Accept and Decline, and a footer to create a guild. State comes from game::SocialState;
    // command results set the status line.
    class UIGuild : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::GUILD;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIGuild();

        void update() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void send_scroll(double yoffset) override;
        void toggle_active() override;

        // Presents a guild command's outcome text.
        void result(const std::string& text, bool refused);

    protected:
        enum Buttons : uint16_t { BT_CREATE, BT_INVITE, BT_LEAVE, BT_ACCEPT, BT_DECLINE, BT_PROMOTE, BT_DEMOTE, BT_EXPEL };

        // One card: a member, or the pending invitation outside a guild.
        struct Row
        {
            int32_t id;
            std::string name, detail;
            bool invite, online;
            int32_t rank;
            // Actions the viewer's rank allows on this member.
            bool promote, demote, expel;
        };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const std::vector<Row>& rows() const { return entries; }
        bool in_guild() const { return member; }
        int selected_row() const { return selected; }
        void select_row(int index);
        // The status line as drawn: the last command's state, else the online count.
        const std::string& status() const { return note.get_text(); }
        const std::string& capacity() const { return capacity_text; }
        size_t first_row() const { return scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible card.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> field_rect() const { return field_box; }
        void type(const std::string& text) { name_field.change_text(text); }

    private:
        struct RowView { Text name, detail; };

        void sync();
        void build_views();
        void arrange();
        // Creates a guild outside one and invites inside one.
        void submit();
        // Notes a sent command, or that nothing was sent.
        void sent(uint64_t request);
        void refuse(std::string text);
        void release_focus();
        bool shows_field() const { return !member || can_invite; }
        std::optional<size_t> find(int32_t id, bool invite) const;

        std::vector<Row> entries;
        std::vector<RowView> views;
        std::string message, capacity_text, name_text, notice_text;
        bool member = false, can_invite = false, can_leave = false, refused = false, waiting = false;
        uint64_t seen = 0;
        PanelScroll scroll;
        Textfield name_field;
        Text guild_name, notice, create_hint, invite_hint, empty_text, note, header_note;
        Rectangle<int16_t> band, list, field_box, note_area;
        size_t visible = 1;
        int selected = -1;
        uint64_t row_press = 0;
    };
}
#endif
