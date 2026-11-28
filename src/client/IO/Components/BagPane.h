#pragma once
#include "PanelList.h"
#include "SlotGrid.h"

#include "../../Graphics/Text.h"

#include <optional>
#include <vector>

namespace jrc
{
    // Bag column beside another view (storage, trade): a "Bag" title row with a mesos chip and room for the
    // owner's header action, the shown tab's occupied slots in a SlotGrid, and a footer row for the owner's
    // actions. It polls the inventory on update, so owners need no change hook. Screen UI pixels.
    class BagPane
    {
    public:
        explicit BagPane(const Inventory& inventory);

        // Pane rectangle: padded header and footer rows of one touch target with the grid between.
        void set_area(const Rectangle<int16_t>& pane);
        const Rectangle<int16_t>& area() const { return pane; }
        const Rectangle<int16_t>& header() const { return top; }
        const Rectangle<int16_t>& footer() const { return bottom; }

        // Shows a tab from the top with nothing selected.
        void set_tab(InventoryType::Id tab);
        InventoryType::Id tab() const { return shown; }

        // Reloads the slots when the tab's contents changed, clearing the selection, and refreshes the mesos.
        // Reads ItemData: call from update.
        void update();
        // Card, divider, title, the mesos chip ending at chip_right, and the grid.
        void draw(int16_t chip_right) const;

        SlotGrid& grid() { return slots; }
        const SlotGrid& grid() const { return slots; }
        const std::vector<InventoryItem>& items() const { return held; }
        std::optional<InventoryItem> selected() const;

    private:
        const Inventory& inventory;
        InventoryType::Id shown = InventoryType::EQUIP;
        std::vector<InventoryItem> held;
        bool loaded = false;
        SlotGrid slots;
        Text title, mesos;
        Rectangle<int16_t> pane, top, bottom;
    };
}
