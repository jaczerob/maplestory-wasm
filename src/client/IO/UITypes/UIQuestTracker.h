#pragma once
#include "../UIDragElement.h"
#include "../../Character/QuestLog.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <set>
#include <vector>

namespace jrc
{
    class Inventory;

    // Tracked quest progress in the HUD quest rect, or a launcher and popover when collapsed.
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
        Rectangle<int16_t> get_bounds() const;
        UIElement::Type get_type() const override;
        void refresh();
        void toggle_quest(int16_t qid);

    protected:
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        std::optional<Rectangle<int16_t>> draw_bounds() const override { return get_bounds(); }

    private:
        enum Buttons : uint16_t { BT_QUEST0 };
        struct TrackedQuest
        {
            int16_t qid;
            Text title;
            Text objectives;
            int16_t height;
        };
        void reanchor();
        void open_journal(int16_t qid);
        void refresh_collapsed_text();
        void draw_collapsed() const;
        Rectangle<int16_t> journal_button() const;

        static constexpr size_t MAX_TRACKED = 5;
        // Narrowest wrap width; Text layout cannot wrap below one glyph.
        static constexpr int16_t MIN_TEXT_WIDTH = 40;

        const Inventory& inventory;
        const Questlog& questlog;
        Rectangle<int16_t> area;
        Rectangle<int16_t> popover;
        bool collapsed = false;
        bool expanded = false;
        uint64_t last_press = 0;
        int16_t body_height = 0;
        std::set<int16_t> excluded;
        std::vector<int16_t> preferred;
        std::vector<TrackedQuest> tracked;
        Texture top;
        Texture center;
        Texture bottom;
        Text header;
        Text empty;
        Text more;
        Text summary_title;
        Text summary_progress;
        Text detail_title;
        Text details;
    };
}
