#include "EquipInventoryLayout.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        struct Entry
        {
            Equipslot::Id id;
            const char* label;
        };

        constexpr size_t PER_SIDE = 9;
        constexpr Entry LEFT[PER_SIDE] = {
            {Equipslot::CAP, "Cap"}, {Equipslot::FACEACC, "Face"}, {Equipslot::EYEACC, "Eye"},
            {Equipslot::EARRINGS, "Ear"}, {Equipslot::TOP, "Top"}, {Equipslot::PANTS, "Pants"},
            {Equipslot::SHOES, "Shoes"}, {Equipslot::GLOVES, "Glove"}, {Equipslot::CAPE, "Cape"}};
        constexpr Entry RIGHT[PER_SIDE] = {
            {Equipslot::WEAPON, "Weap"}, {Equipslot::SHIELD, "Shld"}, {Equipslot::RING, "Ring"},
            {Equipslot::RING2, "Ring"}, {Equipslot::RING3, "Ring"}, {Equipslot::RING4, "Ring"},
            {Equipslot::PENDANT, "Pend"}, {Equipslot::MEDAL, "Medal"}, {Equipslot::BELT, "Belt"}};
    }

    Point<int16_t> EquipInventoryLayout::Slot::icon_position() const
    {
        return bounds.getlt() + Point<int16_t>((bounds.width() - 32) / 2, (bounds.height() - 32) / 2);
    }

    EquipInventoryLayout::EquipInventoryLayout(const Rectangle<int16_t>& area, int16_t cell, int16_t gap, bool cash)
    {
        const int pitch = cell + gap;
        const int rows = std::max(1, (area.height() + gap) / pitch);
        const int columns = (static_cast<int>(PER_SIDE) + rows - 1) / rows;
        const int used_rows = static_cast<int>(std::min<size_t>(PER_SIDE, rows));
        const int top = area.t() + (area.height() - (used_rows * pitch - gap)) / 2;
        const int16_t offset = cash ? 100 : 0;

        for (int side = 0; side < 2; ++side)
        {
            const Entry* entries = side ? RIGHT : LEFT;
            for (int i = 0; i < static_cast<int>(PER_SIDE); ++i)
            {
                const int column = i / rows;
                const int x = side ? area.r() - cell - column * pitch : area.l() + column * pitch;
                const int y = top + (i % rows) * pitch;
                slots.push_back({entries[i].id, static_cast<int16_t>(entries[i].id + offset), entries[i].label,
                    {static_cast<int16_t>(x), static_cast<int16_t>(x + cell), static_cast<int16_t>(y),
                        static_cast<int16_t>(y + cell)}});
            }
        }

        const auto left = static_cast<int16_t>(area.l() + (columns - 1) * pitch + cell + gap);
        const auto right = static_cast<int16_t>(area.r() - (columns - 1) * pitch - cell - gap);
        if (right - left >= cell)
            preview = {left, right, area.t(), area.b()};
    }

    const std::vector<EquipInventoryLayout::Slot>& EquipInventoryLayout::get_slots() const
    {
        return slots;
    }

    const EquipInventoryLayout::Slot* EquipInventoryLayout::slot_at(Point<int16_t> position) const
    {
        for (const Slot& slot : slots)
            if (position.x() >= slot.bounds.l() && position.x() < slot.bounds.r()
                && position.y() >= slot.bounds.t() && position.y() < slot.bounds.b())
                return &slot;
        return nullptr;
    }

    const Rectangle<int16_t>& EquipInventoryLayout::get_preview() const
    {
        return preview;
    }
}
