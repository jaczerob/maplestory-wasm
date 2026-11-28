#ifdef KITTY_TYPED_GAME
#include "UIMonsterBook.h"

#include "UICharInfoData.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../../Constants.h"
#include "../../Character/MonsterBook.h"
#include "../../Data/ItemData.h"
#include "../../Net/MonsterBook.h"

#include <array>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double LINE = 20;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::vector<std::string> chapter_labels()
        {
            std::vector<std::string> labels;
            for (size_t i = 0; i < monster_book::CHAPTERS; ++i) labels.push_back(monster_book::chapter_label(i));
            return labels;
        }

        std::string cards_text(size_t count) { return std::to_string(count) + (count == 1 ? " card" : " cards"); }

        PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }
    }

    UIMonsterBook::UIMonsterBook()
        : UIPanel("Monster Book", chapter_labels(), NAVIGATION), summary_text(Text::A12B, Text::LEFT, Text::WHITE),
          cover_text(Text::A12M, Text::LEFT, Text::WHITE), detail_text(Text::A12M, Text::LEFT, Text::WHITE),
          empty_text(Text::A12M, Text::CENTER, Text::WHITE, "No cards in this chapter yet."),
          note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_SET] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Set Cover");
        buttons[BT_CLEAR] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Clear Cover", PanelButton::SECONDARY);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    // The book changes outside the panel; its revision tells when to reload names and icons.
    void UIMonsterBook::update()
    {
        UIPanel::update();
        if (seen != monster_book::book().get_revision()) sync();
    }

    void UIMonsterBook::send_scroll(double yoffset) { grid.scroll_wheel(yoffset); }

    void UIMonsterBook::sync()
    {
        const auto& book = monster_book::book();
        seen = book.get_revision();
        std::array<size_t, monster_book::CHAPTERS> counts{};
        for (const auto& [card, level] : book.get_cards()) ++counts[monster_book::chapter(card)];
        for (size_t i = 0; i < counts.size(); ++i) set_tab_caption(i, counts[i] ? cards_text(counts[i]) : "");

        const auto& s = book.get_summary();
        summary_text.change_text(s.level ? "Book level " + std::to_string(s.level) + " - " + cards_text(s.total) + " (" +
            std::to_string(s.normal) + " normal, " + std::to_string(s.special) + " special)" :
            "The monster book is unavailable.");
        const int32_t cover_card = book.get_cover();
        cover_text.change_text(!cover_card ? "No cover" : "Cover: " +
            (s.cover_mob ? char_info::mob_name(s.cover_mob) : monster_book::card_name(cover_card)));
        show_chapter();
    }

    // Keeps the selected card while it stays in the chapter.
    void UIMonsterBook::show_chapter()
    {
        const int32_t keep = selected_card();
        shown.clear();
        std::vector<SlotGrid::Slot> slots;
        for (const auto& [card, level] : monster_book::book().get_cards())
        {
            if (monster_book::chapter(card) != selected_tab()) continue;
            shown.push_back(card);
            slots.push_back({ItemData::get(card).get_icon(false), level});
        }
        grid.set_slots(slots);
        grid.select(-1);
        for (size_t i = 0; i < shown.size(); ++i)
            if (shown[i] == keep) grid.select(static_cast<int>(i));
        refresh();
    }

    void UIMonsterBook::tab_changed(size_t)
    {
        grid.reset();
        show_chapter();
    }

    int32_t UIMonsterBook::selected_card() const
    {
        const int index = grid.selected();
        return index >= 0 && static_cast<size_t>(index) < shown.size() ? shown[index] : 0;
    }

    void UIMonsterBook::select_card(int index)
    {
        grid.select(index);
        refresh();
    }

    // The detail line names the selection; the cover buttons wait for a pending command.
    void UIMonsterBook::refresh()
    {
        const auto& book = monster_book::book();
        const int32_t card = selected_card(), cover_card = book.get_cover();
        detail_text.change_text(!card ? (shown.empty() ? "" : "Select a card.") : monster_book::card_name(card) +
            " - Level " + std::to_string(book.get_level(card)) + " of " + std::to_string(monster_book::MAX_LEVEL) +
            (card == cover_card ? " - Cover" : ""));
        panel_button(buttons.at(BT_SET)).set_enabled(!pending && card && card != cover_card);
        panel_button(buttons.at(BT_CLEAR)).set_enabled(!pending && cover_card);
    }

    void UIMonsterBook::sent(uint64_t request)
    {
        pending = request != 0;
        refused = !pending;
        note.change_text(pending ? "Changing the cover..." : monster_book::COVER_UNSENT);
        refresh();
    }

    void UIMonsterBook::result(const std::string& text, bool was_refused)
    {
        pending = false;
        refused = was_refused;
        note.change_text(text);
        refresh();
    }

    // Header lines, the chapter's card grid, the status line, then the detail line beside the cover buttons.
    void UIMonsterBook::layout_content()
    {
        const auto area = content();
        const int line = px(LINE), gap = px(GAP), footer = area.b() - px(TARGET);
        auto& set = panel_button(buttons.at(BT_SET));
        auto& clear = panel_button(buttons.at(BT_CLEAR));
        const auto row = make_rect(area.l(), area.r(), footer, area.b());
        const int left = PanelButton::place_row({&set, &clear}, Rect(row.getlt() - position, row.getrb() - position));
        detail_area = make_rect(area.l(), left + position.x() - gap, footer, area.b());
        note_area = make_rect(area.l(), area.r(), footer - gap - line, footer - gap);
        grid_area = make_rect(area.l(), area.r(), area.t() + 2 * line + gap, note_area.t() - gap);
        grid.set_area(grid_area);
    }

    void UIMonsterBook::draw_content(float) const
    {
        const auto area = content();
        const int line = px(LINE);
        draw_text_in(summary_text, make_rect(area.l(), area.r(), area.t(), area.t() + line), Text::LEFT, UIStyle::TEXT);
        draw_text_in(cover_text, make_rect(area.l(), area.r(), area.t() + line, area.t() + 2 * line), Text::LEFT,
            UIStyle::TEXT_MUTED);
        grid.draw();
        // The cover keeps a steel outline in its chapter.
        const int32_t cover_card = monster_book::book().get_cover();
        for (size_t i = 0; i < shown.size(); ++i)
            if (shown[i] == cover_card && !card_rect(i).empty())
                UIStyle::draw_outline(card_rect(i), UIStyle::SLOT_RADIUS, px(2), UIStyle::STEEL);
        if (shown.empty()) draw_text_in(empty_text, grid_area, Text::CENTER, UIStyle::TEXT_MUTED);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : pending ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
        draw_text_in(detail_text, detail_area, Text::LEFT, UIStyle::TEXT);
    }

    Button::State UIMonsterBook::button_pressed(uint16_t id)
    {
        if (buttons.at(id)->get_state() == Button::DISABLED) return Button::DISABLED;
        if (id == BT_SET) sent(monster_book::set_cover(selected_card()));
        else if (id == BT_CLEAR) sent(monster_book::set_cover(0));
        // A sent command disables both buttons until its reply.
        return buttons.at(id)->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    UIElement::CursorResult UIMonsterBook::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (grid.cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (const int slot = grid.slot_at(cursorpos); slot >= 0)
        {
            // One selection per press, so holding the button does not reselect.
            if (const uint64_t press = UI::get().get_cursor_press_id(); down && press != row_press)
            {
                row_press = press;
                select_card(slot);
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIMonsterBook::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (grid.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }
}
#endif
