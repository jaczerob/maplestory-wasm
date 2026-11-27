#pragma once
#include "../Components/PanelList.h"
#include "../Components/PanelScroll.h"
#include "../Components/PanelShell.h"
#include "../../Character/QuestLog.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <string>
#include <vector>

namespace jrc
{
    class CharLook;
    class CharStats;
    class Inventory;

    // Quest log: In Progress, Available, and Completed navigation, quest cards (area tag over the title, progress
    // at the right), and a detail pane with the character, the quest's title, starting level, reward tiles, its
    // description, and Forfeit and Track.
    class UIQuestLog : public UIPanel
    {
    public:
        static constexpr Type TYPE = QUESTLOG;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIQuestLog(const CharStats& stats, const Inventory& inventory, const Questlog& questlog,
            const CharLook* look = nullptr);

        void update() override;
        void send_scroll(double yoffset) override;
        // Packet entry points: they only mark the lists stale; assets load in update().
        void refresh();
        // Opens the quest's section and selects it.
        void show_quest(int16_t qid);

    protected:
        enum Tab : size_t { TAB_IN_PROGRESS, TAB_AVAILABLE, TAB_COMPLETED };
        enum Buttons : uint16_t { BT_TRACK, BT_FORFEIT };

        // A reward tile: an item or meso icon, or EXP lettering, over a count strip.
        struct Reward
        {
            Texture icon;
            Text count;
            bool exp = false;
        };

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
        Rectangle<int16_t> preview_rect() const { return preview; }
        Rectangle<int16_t> band_rect() const { return band; }
        const std::vector<Reward>& reward_tiles() const { return rewards; }
        // Screen rectangle of a drawn reward tile; empty past the row.
        Rectangle<int16_t> reward_bounds(size_t index) const;
        const std::string& detail_body() const { return body_string; }
        size_t detail_first() const { return detail_scroll.first(); }
        bool detail_scrollable() const { return detail_scroll.scrollable(); }

    private:
        void rebuild();
        void rebuild_entries();
        void build_cards();
        void build_detail();
        void build_rewards(int16_t qid);
        void layout_detail();
        void update_extents();
        void select(int16_t qid);
        void sync_buttons();
        // Track and Forfeit act on a selected in-progress quest.
        bool actionable() const;
        // Tiles drawn in the reward row; the last one counts any that do not fit.
        size_t shown_rewards() const;
        // Card progress: "2/5" for kills and items, "Ready" when complete, or the level for available quests.
        std::string progress(int16_t qid) const;

        const CharStats& stats;
        const Inventory& inventory;
        const Questlog& questlog;
        const CharLook* look;

        std::vector<int16_t> entries;
        std::vector<Text> progress_text;
        PanelList cards;
        Texture meso_icon;
        std::vector<Reward> rewards;
        int16_t selected = -1;
        int16_t pending = -1;
        bool stale = true;
        bool over_detail = false;
        uint64_t row_press = 0;

        Rectangle<int16_t> list;
        Rectangle<int16_t> detail;
        Rectangle<int16_t> preview;
        Rectangle<int16_t> band;
        Rectangle<int16_t> level_row;
        Rectangle<int16_t> tiles;
        Rectangle<int16_t> footer;
        Rectangle<int16_t> body;
        size_t step = 1;
        PanelScroll detail_scroll;

        std::string title_string;
        std::string body_string;
        Text name;
        Text title;
        Text level_label;
        Text level_value;
        Text rewards_label;
        Text no_rewards;
        Text exp_mark;
        Text more;
        Text body_text;
        Text notice;
        Text hint;
    };
}
