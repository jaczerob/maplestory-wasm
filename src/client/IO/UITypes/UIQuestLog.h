#pragma once
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../../Character/QuestLog.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <array>
#include <set>
#include <string>
#include <vector>

namespace jrc
{
    class CharStats;
    class Inventory;

    // Quest log: Available, In Progress, and Completed tabs, a quest list, and the selected quest's details.
    class UIQuestLog : public UIPanel
    {
    public:
        static constexpr Type TYPE = QUESTLOG;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIQuestLog(const CharStats& stats, const Inventory& inventory, const Questlog& questlog);

        void update() override;
        void send_scroll(double yoffset) override;
        // Packet entry points: they only mark the lists stale; assets load in update().
        void refresh();
        // Opens the quest's tab and selects it.
        void show_quest(int16_t qid);

    protected:
        enum Tab : size_t { TAB_AVAILABLE, TAB_IN_PROGRESS, TAB_COMPLETED };
        enum Buttons : uint16_t { BT_TRACK, BT_FORFEIT };

        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        int16_t selected_quest() const { return selected; }
        size_t row_count() const { return rows.size(); }
        // Quest id of a list row; negative for a category heading.
        int16_t row_quest(size_t row) const { return rows.at(row).qid; }
        size_t first_row() const { return list_scroll.first(); }
        size_t visible_rows() const { return visible; }
        // Screen rectangle of a visible list slot.
        Rectangle<int16_t> row_rect(size_t slot) const;
        Rectangle<int16_t> list_rect() const { return list; }
        Rectangle<int16_t> detail_rect() const { return detail; }
        Rectangle<int16_t> body_rect() const { return body; }
        bool stacked() const { return list.b() <= detail.t() && list.l() == detail.l(); }
        const std::string& detail_body() const { return body_string; }
        size_t detail_first() const { return detail_scroll.first(); }
        bool detail_scrollable() const { return detail_scroll.scrollable(); }

    private:
        enum Icon : uint8_t { ICON_AVAILABLE, ICON_PROGRESS, ICON_READY, ICON_DONE, ICON_COUNT };
        struct Row
        {
            int16_t qid; // A negative id denotes a category heading.
            std::string category;
            Text label;
            Icon icon;
        };

        void rebuild();
        void rebuild_entries();
        void build_rows();
        void build_detail();
        void layout_detail();
        void update_extents();
        void select_row(size_t row);
        void draw_row(const Row& row, const Rectangle<int16_t>& box) const;
        int row_at(Point<int16_t> cursorpos) const;
        void sync_buttons();

        const CharStats& stats;
        const Inventory& inventory;
        const Questlog& questlog;

        std::vector<int16_t> entries;
        std::vector<Row> rows;
        std::set<std::string> collapsed;
        std::array<Texture, ICON_COUNT> icons;
        int16_t selected = -1;
        int16_t pending = -1;
        bool stale = true;
        bool over_detail = false;
        uint64_t row_press = 0;

        Rectangle<int16_t> list;
        Rectangle<int16_t> detail;
        Rectangle<int16_t> head;
        Rectangle<int16_t> body;
        int16_t row_height = 0;
        size_t visible = 1;
        size_t step = 1;
        PanelScroll list_scroll;
        PanelScroll detail_scroll;

        std::string title_string;
        std::string subtitle_string;
        std::string body_string;
        Text title;
        Text subtitle;
        Text body_text;
        Text notice;
        Text hint;
    };
}
