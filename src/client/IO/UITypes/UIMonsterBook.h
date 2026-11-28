#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelShell.h"
#include "../Components/SlotGrid.h"

#include <string>
#include <vector>

namespace jrc
{
    // Monster book panel: chapter rows with their card counts, the book level and counts, the cover, the chapter's
    // collected cards with their levels, and Set Cover and Clear Cover. Cards come from monster_book::book();
    // MonsterBookCoverResult sets the status line.
    class UIMonsterBook : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::MONSTERBOOK;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIMonsterBook();

        void update() override;
        void send_scroll(double yoffset) override;

        // Presents the cover command's outcome text.
        void result(const std::string& text, bool refused);

    protected:
        enum Buttons : uint16_t { BT_SET, BT_CLEAR };

        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // Card IDs of the shown chapter, ascending.
        const std::vector<int32_t>& cards() const { return shown; }
        // The selected card, or zero.
        int32_t selected_card() const;
        void select_card(int index);
        const std::string& summary() const { return summary_text.get_text(); }
        const std::string& cover() const { return cover_text.get_text(); }
        const std::string& detail() const { return detail_text.get_text(); }
        // The status line as drawn: the cover command's state or outcome.
        const std::string& status() const { return note.get_text(); }
        Rectangle<int16_t> card_rect(size_t index) const { return grid.slot_bounds(index); }

    private:
        void sync();
        void show_chapter();
        void refresh();
        void sent(uint64_t request);

        SlotGrid grid;
        std::vector<int32_t> shown;
        Text summary_text, cover_text, detail_text, empty_text, note;
        Rectangle<int16_t> grid_area, detail_area, note_area;
        uint64_t seen = ~uint64_t{0}, row_press = 0;
        bool pending = false, refused = false;
    };
}
#endif
