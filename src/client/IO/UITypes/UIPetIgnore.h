#pragma once
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include <vector>

namespace jrc
{
    // Opens the Item Ignore list of the owner's summoned pet.
    void open_pet_ignore(int32_t pet_id);

    // A summoned pet's v83 item ignore list, opened from the Bag's Pet layer while it wears the Item Ignore
    // Pendant. Rows are the ignored items and the bag's other items; selecting a row toggles it, Save sends the list.
    class UIPetIgnore : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::PETIGNORE;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UIPetIgnore(const Inventory& inventory, int32_t pet_id);

        void update() override;
        void send_scroll(double yoffset) override;

    protected:
        enum Buttons : uint16_t { BT_SAVE };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        // Item IDs in row order and the ones the pet ignores.
        const std::vector<int32_t>& rows() const { return items; }
        const std::vector<int32_t>& ignored_items() const { return ignored; }
        const PanelList& item_list() const { return list; }
        // Ignores the row's item, or stops ignoring it.
        void toggle(size_t row);

    private:
        int32_t pet_id;
        std::vector<int32_t> items, ignored;
        PanelList list;
        bool rows_stale = true;
        Rectangle<int16_t> pane;
        Point<int16_t> last_cursor;
    };
}
