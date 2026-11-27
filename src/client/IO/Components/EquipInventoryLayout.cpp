#include "EquipInventoryLayout.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using UIIcons::Glyph;

        struct Entry
        {
            Equipslot::Id id;
            Glyph glyph;
        };

        constexpr size_t PER_SIDE = 9;
        static_assert(EquipInventoryLayout::COLUMNS * EquipInventoryLayout::ROWS >= PER_SIDE);
        constexpr Entry LEFT[PER_SIDE] = {
            {Equipslot::CAP, Glyph::CAP}, {Equipslot::FACEACC, Glyph::FACE}, {Equipslot::EYEACC, Glyph::GLASSES},
            {Equipslot::EARRINGS, Glyph::EARRING}, {Equipslot::TOP, Glyph::EQUIPMENT}, {Equipslot::PANTS, Glyph::PANTS},
            {Equipslot::SHOES, Glyph::SHOES}, {Equipslot::GLOVES, Glyph::GLOVE}, {Equipslot::CAPE, Glyph::CAPE}};
        constexpr Entry RIGHT[PER_SIDE] = {
            {Equipslot::WEAPON, Glyph::SWORD}, {Equipslot::SHIELD, Glyph::SHIELD}, {Equipslot::RING, Glyph::RING},
            {Equipslot::RING2, Glyph::RING}, {Equipslot::RING3, Glyph::RING}, {Equipslot::RING4, Glyph::RING},
            {Equipslot::PENDANT, Glyph::PENDANT}, {Equipslot::MEDAL, Glyph::MEDAL}, {Equipslot::BELT, Glyph::BELT}};
    }

    Point<int16_t> EquipInventoryLayout::Slot::icon_position() const
    {
        return bounds.getlt() + Point<int16_t>((bounds.width() - 32) / 2, (bounds.height() - 32) / 2);
    }

    EquipInventoryLayout::EquipInventoryLayout(const Rectangle<int16_t>& area, int16_t cell, int16_t gap, bool cash)
    {
        const int pitch = cell + gap;
        // Rows spread over the area's height, never closer than one pitch.
        const int row_pitch = std::max(pitch, (area.height() - cell) / (ROWS - 1));
        const int span = (ROWS - 1) * row_pitch + cell;
        const int top = area.t() + (area.height() - span) / 2;
        const int16_t offset = cash ? 100 : 0;

        for (int side = 0; side < 2; ++side)
        {
            const Entry* entries = side ? RIGHT : LEFT;
            for (int i = 0; i < static_cast<int>(PER_SIDE); ++i)
            {
                const int column = i / ROWS;
                const int x = side ? area.r() - cell - column * pitch : area.l() + column * pitch;
                const int y = top + (i % ROWS) * row_pitch;
                slots.push_back({entries[i].id, static_cast<int16_t>(entries[i].id + offset), entries[i].glyph,
                    {static_cast<int16_t>(x), static_cast<int16_t>(x + cell), static_cast<int16_t>(y),
                        static_cast<int16_t>(y + cell)}});
            }
        }

        const auto left = static_cast<int16_t>(area.l() + COLUMNS * pitch);
        const auto right = static_cast<int16_t>(area.r() - COLUMNS * pitch);
        if (right - left >= cell)
            preview = {left, right, static_cast<int16_t>(top), static_cast<int16_t>(top + span)};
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
