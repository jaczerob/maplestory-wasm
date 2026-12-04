#pragma once
#include "UIIcons.h"

#include "../../Character/Look/EquipSlot.h"
#include "../../Template/Rectangle.h"

#include <vector>

namespace jrc
{
    // Equipment slots in two columns on each side of a character preview. Hitboxes and
    // inventory addresses share one slot definition; all rectangles are screen pixels.
    class EquipInventoryLayout
    {
    public:
        // The normal or cash equipment, or one pet's v83 ability equipment.
        enum Layer : uint8_t { NORMAL, CASH, PET };

        struct Slot
        {
            Equipslot::Id equip_slot;
            // Address in the EQUIPPED inventory; cash items sit 100 above their normal slot.
            int16_t inventory_slot;
            // Item-type outline shown while the slot is empty.
            UIIcons::Glyph glyph;
            Rectangle<int16_t> bounds;

            // Top-left of a 32 px item icon centered in the slot.
            Point<int16_t> icon_position() const;
        };

        // Slot columns per side and rows per column.
        static constexpr int COLUMNS = 2, ROWS = 5;

        EquipInventoryLayout() = default;
        // Square slots of the given size, rows spread over area's height; the middle remains for the preview.
        // pet is the active pet ordinal the PET layer shows.
        EquipInventoryLayout(const Rectangle<int16_t>& area, int16_t cell, int16_t gap, Layer layer, size_t pet = 0);

        const std::vector<Slot>& get_slots() const;
        const Slot* slot_at(Point<int16_t> position) const;
        // Empty when the area leaves no room for a preview.
        const Rectangle<int16_t>& get_preview() const;

    private:
        std::vector<Slot> slots;
        Rectangle<int16_t> preview;
    };
}
