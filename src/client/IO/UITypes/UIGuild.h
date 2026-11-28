#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelControls.h"
#include "../Components/PanelField.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"

#include "owner_social.pb.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Guild panel. Members tab: in a guild, the name and notice, member cards with rank title, level and channel, the
    // member count over the capacity in the header, Promote, Demote and Expel on the selected member as the viewer's
    // rank allows, and a footer with Invite (leader and jr. master) and Leave (not the leader); outside one, the
    // pending invitation with Accept and Decline and a footer to create a guild. Board tab (members): the thread list,
    // a thread with its replies, and the post editor. Settings tab (leader and jr. master): the notice; for the leader
    // also the rank titles, the emblem, the capacity and Disband. State comes from game::SocialState; command results
    // set the status line.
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

        // Presents a guild command's outcome text; an empty text only ends the wait.
        void result(const std::string& text, bool refused);
        // Notes a sent command, or that nothing was sent.
        void sent(uint64_t request);

        // One board card: a thread (id is its local thread id) or a reply (its reply id).
        struct Post
        {
            int32_t id, author;
            std::string title, detail;
            int32_t icon;
            bool notice;
        };

    protected:
        enum Tab : size_t { MEMBERS, BOARD, SETTINGS };
        enum Section : size_t { NOTICE, TITLES, EMBLEM, MANAGE };
        enum class BoardView { LIST, THREAD, COMPOSE };
        enum Buttons : uint16_t
        {
            BT_CREATE, BT_INVITE, BT_LEAVE, BT_ACCEPT, BT_DECLINE, BT_PROMOTE, BT_DEMOTE, BT_EXPEL,
            // Board.
            BT_NEW_POST, BT_PREV, BT_NEXT, BT_BACK, BT_EDIT_POST, BT_DELETE_POST, BT_REPLY, BT_DELETE_REPLY,
            BT_SUBMIT_POST, BT_CANCEL_POST, BT_POST_NOTICE, BT_ICON,
            // Settings; BT_EMBLEM + 2 * part steps a part back, + 1 forward.
            BT_SAVE_NOTICE = BT_ICON + 3, BT_SAVE_TITLES, BT_SAVE_EMBLEM, BT_GROW, BT_DISBAND, BT_EMBLEM
        };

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
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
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
        // Screen rectangle of a visible member card.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> field_rect() const { return name_field.box; }
        void type(const std::string& text) { name_field.set_text(text); }

        BoardView board_view() const { return view; }
        // Thread cards (notice first) in the list, reply cards in a thread.
        const std::vector<Post>& posts() const { return board_posts; }
        const Post& opened() const { return opened_post; }
        const std::string& page_text() const { return page_label.get_text(); }
        int selected_post() const { return picked; }
        // Screen rectangle of a visible board card.
        Rectangle<int16_t> post_rect(size_t slot) const;
        size_t visible_posts() const { return post_slots; }
        bool editing_notice() const { return compose_notice; }
        int32_t post_icon() const { return compose_icon; }
        PanelField& title_field() { return post_title; }
        PanelField& body_field() { return post_body; }
        PanelField& reply_input() { return reply_field; }

        bool section_shown(Section section) const;
        Section section() const;
        void show_section(Section section);
        PanelField& notice_input() { return notice_field; }
        PanelField& title_input(size_t rank) { return titles.at(rank); }
        const kitty_game_v1_GuildEmblem& emblem() const { return emblem_draft; }
        const std::string& emblem_text(size_t part) const { return emblem_labels.at(part).get_text(); }
        Rectangle<int16_t> segment_rect(Section section) const;

    private:
        struct RowView { Text name, detail; };

        void sync();
        void sync_board();
        void build_views();
        void arrange();
        void layout_members();
        void layout_board();
        void layout_settings();
        void draw_members() const;
        void draw_board() const;
        void draw_settings() const;
        // The visible board cards.
        void draw_cards() const;
        // Thread icon art: Emoticon/Basic for 0-2, Emoticon/Cash for 100-107; null otherwise.
        const Texture* icon_art(int32_t icon) const;
        CursorResult board_cursor(bool down, Point<int16_t> cursorpos);
        CursorResult settings_cursor(bool down, Point<int16_t> cursorpos);
        // Fields of the shown tab and view, for updates and cursor routing.
        std::vector<PanelField*> shown_fields();
        // Creates a guild outside one and invites inside one.
        void submit();
        void post();
        void reply();
        void compose(bool edit);
        void prefill();
        void save_titles();
        void refuse(std::string text);
        void release_focus();
        void reload_emblem();
        bool shows_field() const { return !member || can_invite; }
        std::optional<size_t> find(int32_t id, bool invite) const;
        const kitty_game_v1_GuildState& guild_state() const;

        std::vector<Row> entries;
        std::vector<RowView> views;
        std::string message, capacity_text, name_text, notice_text, online_text;
        bool member = false, can_invite = false, can_leave = false, refused = false, waiting = false;
        uint64_t seen = 0;
        PanelScroll scroll;
        PanelField name_field;
        Text guild_name, notice, empty_text, note, header_note;
        Rectangle<int16_t> band, list, note_area;
        size_t visible = 1;
        int selected = -1;
        uint64_t row_press = 0;

        // Board.
        BoardView view = BoardView::LIST;
        uint64_t board_seen = 0;
        int32_t list_page = 0, reply_page = 0, pages = 1, reply_pages = 1;
        std::vector<Post> board_posts;
        std::vector<std::array<Text, 2>> post_views;
        Post opened_post{};
        Text opened_title, opened_detail, opened_body, page_label, board_empty, icon_label, notice_label;
        PanelScroll board_scroll;
        size_t post_slots = 1;
        int picked = -1;
        Rectangle<int16_t> board_list, thread_band, body_area, icon_row;
        PanelField post_title, post_body, reply_field;
        int32_t compose_icon = 0, editing = -1;
        bool compose_notice = false;
        std::array<Texture, 3> basic_icons;
        std::array<Texture, 8> cash_icons;

        // Settings.
        SegmentedControl sections;
        PanelField notice_field;
        std::array<PanelField, 5> titles;
        kitty_game_v1_GuildEmblem emblem_draft{};
        std::array<Text, 4> emblem_labels;
        std::array<Rectangle<int16_t>, 4> emblem_rows;
        Rectangle<int16_t> emblem_preview, segment_area, manage_rows[2];
        Texture emblem_background, emblem_mark;
        std::pair<int32_t, int32_t> emblem_loaded{-1, -1};
        Text capacity_line, disband_line;
    };
}
#endif
