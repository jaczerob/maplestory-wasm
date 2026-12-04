#pragma once
#include "../UIDragElement.h"
#include "../../Character/QuestLog.h"
#include "../../Graphics/Text.h"

#include <set>
#include <vector>

namespace jrc
{
    class Inventory;

    // HUD quest tracker: a "Quests" tab chip and a collapse button, over fading rows of tracked quests.
    // On short screens the rows open in the layout's quest popover instead, collapsed by default.
    class UIQuestTracker : public UIDragElement<PosQUESTHELPER>
    {
    public:
        static constexpr Type TYPE = QUESTTRACKER;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UIQuestTracker(const Inventory& inventory, const Questlog& questlog);
        void draw(float inter) const override;
        void update() override;
        void update_screen(int16_t new_width, int16_t new_height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        // The tab row plus the shown rows.
        Rectangle<int16_t> get_bounds() const;
        UIElement::Type get_type() const override;
        // Rebuilds the rows on the next update.
        void refresh();
        void toggle_quest(int16_t qid);
        // Opens the quest log on qid, creating it when absent.
        static void open_journal(int16_t qid);

    protected:
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;
        std::optional<Rectangle<int16_t>> draw_bounds() const override { return get_bounds(); }

    private:
        static constexpr size_t MAX_TRACKED = 5;
        struct Row
        {
            int16_t qid;
            Text region;
            Text objective;
        };

        void reanchor();
        void rebuild();
        // Tab chip, collapse button hit box, and the visible rows (the first one even when empty).
        Rectangle<int16_t> chip() const;
        Rectangle<int16_t> toggle() const;
        Rectangle<int16_t> row(size_t index) const;
        size_t shown_rows() const;
        int row_at(Point<int16_t> cursorpos) const;

        const Inventory& inventory;
        const Questlog& questlog;
        Rectangle<int16_t> area;
        Rectangle<int16_t> rows_area;
        bool forced = false;
        bool open = true;
        bool stale = true;
        int hover = -1;
        uint64_t last_press = 0;
        std::set<int16_t> excluded;
        std::vector<int16_t> preferred;
        std::vector<Row> tracked;
        Text tab_label;
        Text empty;
    };
}
