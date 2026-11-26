#pragma once
#include "../Components/PanelList.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../../Character/QuestLog.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <array>
#include <string>
#include <vector>

namespace jrc
{
    class CharStats;
    class Inventory;

    // Quest log: In Progress, Available, and Completed navigation, quest cards (title, progress, region), and the
    // selected quest's details with Track and Forfeit.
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
        // Opens the quest's section and selects it.
        void show_quest(int16_t qid);

    protected:
        enum Tab : size_t { TAB_IN_PROGRESS, TAB_AVAILABLE, TAB_COMPLETED };
        enum Buttons : uint16_t { BT_TRACK, BT_FORFEIT };

        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        int16_t selected_quest() const { return selected; }
        size_t row_count() const { return entries.size(); }
        int16_t row_quest(size_t row) const { return entries.at(row); }
        const PanelList& quest_list() const { return cards; }
        Rectangle<int16_t> list_rect() const { return list; }
        Rectangle<int16_t> detail_rect() const { return detail; }
        Rectangle<int16_t> body_rect() const { return body; }
        const std::string& detail_body() const { return body_string; }
        size_t detail_first() const { return detail_scroll.first(); }
        bool detail_scrollable() const { return detail_scroll.scrollable(); }

    private:
        enum Icon : uint8_t { ICON_AVAILABLE, ICON_PROGRESS, ICON_READY, ICON_DONE, ICON_COUNT };

        void rebuild();
        void rebuild_entries();
        void build_cards();
        void build_detail();
        void layout_detail();
        void update_extents();
        void select(int16_t qid);
        void sync_buttons();
        // Card progress: "2/5" for kills and items, "Ready" when complete, or the level for available quests.
        std::string progress(int16_t qid) const;

        const CharStats& stats;
        const Inventory& inventory;
        const Questlog& questlog;

        std::vector<int16_t> entries;
        PanelList cards;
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
        size_t step = 1;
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
