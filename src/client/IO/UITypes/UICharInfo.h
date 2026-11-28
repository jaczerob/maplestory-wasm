#pragma once
#include "../Components/PanelShell.h"

#include "../../Character/Look/CharLook.h"
#include "../../Net/PlayerInfo.h"

#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Character info window titled with the name: a character card (preview, level and job, guild, alliance, and
    // fame between - and + buttons for others) beside Equipment, Pets, Mount, Wish List, Book and Medal tabs over a
    // status line. Each tab shows its item slots above its text lines; an Equipment or Wish List slot selects to
    // name its item.
    class UICharInfo : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::CHARINFO;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        enum Tab : size_t { EQUIPMENT, PETS, MOUNT, WISH_LIST, BOOK, MEDAL, NUM_TABS };
        enum Buttons : uint16_t { BT_FAME_UP, BT_FAME_DOWN };

        // self hides the fame buttons; the preview is left out without a look.
        UICharInfo(player_info::Profile profile, bool self, std::optional<CharLook> look = std::nullopt);

        // A FameResult arrived: the buttons re-enable, text replaces the status line and an accepted change
        // shows the new fame. Ignored unless this window asked.
        void fame_answered(const std::string& text, bool accepted, int32_t fame);
        // ActorMountStats arrived for the shown character: a shown mount takes the new growth.
        void mount_changed(uint32_t level, uint32_t exp, uint32_t tiredness);
        int32_t target() const { return info.character_id; }

    protected:
        // An item slot: item ID, icon and name, read in load_art.
        struct Slot
        {
            int32_t item_id = 0;
            Texture icon;
            std::string name;
        };

        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // Character card lines below the preview (the last is the fame row), and a tab's lines below its slots.
        std::vector<std::string> card_lines() const;
        std::vector<std::string> lines(size_t tab) const;
        // Item slots of a tab.
        const std::vector<Slot>& slots(size_t tab) const;
        const std::string& status() const { return message; }
        bool fame_pending() const { return pending; }
        int selected_slot() const { return selected; }
        // Screen rectangles set by layout_content; slot and row rectangles of the current tab.
        Rectangle<int16_t> character_card() const { return card; }
        Rectangle<int16_t> preview_area() const { return preview; }
        Rectangle<int16_t> detail_pane() const { return detail; }
        Rectangle<int16_t> status_line() const { return note_area; }
        const std::vector<Rectangle<int16_t>>& slot_rects() const { return slot_areas; }
        const std::vector<Rectangle<int16_t>>& row_rects() const { return row_areas; }

    private:
        // Applies the fame state to the buttons and status line, then lays out again.
        void refresh();

        player_info::Profile info;
        bool self;
        std::optional<CharLook> look;
        bool pending = false;
        bool refused = false;
        std::string message;
        int selected = -1;

        // Read in load_art: each tab's slots, the cover's monster and the medal quest names.
        std::vector<std::vector<Slot>> tab_slots;
        std::string cover_name;
        std::vector<std::string> quest_names;

        std::vector<Rectangle<int16_t>> card_areas, slot_areas, row_areas;
        Rectangle<int16_t> card, preview, detail, note_area;

        std::vector<Text> card_texts, row_texts;
        // Slots show no count.
        Text note, no_count;
    };
}
