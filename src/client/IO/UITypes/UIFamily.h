#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../../Net/Family.h"

#include <array>
#include <string>
#include <vector>

namespace jrc
{
    // Family panel. In a family: the family name, the owner's reputation and the precepts over the pedigree chart
    // (leader, seniors, the owner, co-junior, juniors and theirs, indented by generation, each with its relation,
    // level, reputation and channel), the member and generation counts in the header. Any pending invitation shows
    // as a card with Accept and Decline. The footer has Found (outside a family), Add Junior (while a junior seat is
    // free), Precepts (the leader) and Leave (any junior). State comes from game::SocialState; command results set
    // the status line.
    class UIFamily : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::FAMILY;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIFamily();

        void update() override;
        void send_scroll(double yoffset) override;

        // Notes a sent command, or that nothing was sent.
        void sent(uint64_t request);
        // Presents a family command's outcome text.
        void result(const std::string& text, bool refused);

    protected:
        enum Buttons : uint16_t { BT_FOUND, BT_INVITE, BT_PRECEPTS, BT_LEAVE, BT_ACCEPT, BT_DECLINE };

        // One chart card; depth is its generation below the highest shown.
        struct Row
        {
            int32_t id;
            std::string name, detail;
            int depth;
            bool leader, owner, online;
        };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const std::vector<Row>& rows() const { return entries; }
        bool in_family() const { return member; }
        bool invited() const { return invite_senior != 0; }
        // The status line as drawn: the last command's state, else empty.
        const std::string& status() const { return note.get_text(); }
        const std::string& counts() const { return header_note.get_text(); }
        const std::string& reputation() const { return band_texts[1]; }
        const std::string& precepts() const { return band_texts[2]; }
        size_t first_row() const { return scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible chart card, indented by its depth.
        Rectangle<int16_t> row_rect(size_t slot) const;

    private:
        struct RowView { Text name, detail; };

        void sync();
        void arrange();
        void ask_name();
        void ask_precepts();
        void confirm_leave();
        void refuse(const std::string& text);

        std::vector<Row> entries;
        std::vector<RowView> views;
        // The band's name, reputation and precepts lines before fitting.
        std::array<std::string, 3> band_texts;
        std::string invite_line;
        bool member = false, can_invite = false, can_leave = false, can_set = false, refused = false, waiting = false;
        int32_t invite_senior = 0;
        uint64_t seen = 0;
        PanelScroll scroll;
        std::array<Text, 3> band_lines;
        Text invite_text, empty_text, note, header_note;
        Rectangle<int16_t> band, invite_card, list, note_area;
        size_t visible = 1;
    };
}
#endif
