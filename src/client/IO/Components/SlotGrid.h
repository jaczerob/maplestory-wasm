#pragma once
#include "PanelControls.h"
#include "PanelScroll.h"

#include "../../Constants.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <algorithm>
#include <string>
#include <vector>

namespace jrc
{
    // Scrolling grid of 52 CSS px item slots with one selection, over a PanelScroll bar. Screen UI pixels.
    class SlotGrid
    {
    public:
        struct Slot
        {
            Texture icon;
            // Drawn when above one.
            int32_t count = 0;
        };

        // Screen area of the slots and the bar; columns fill its width.
        void set_area(const Rectangle<int16_t>& value)
        {
            area = value;
            cell = Constants::ui_pixels(52);
            gap = Constants::ui_pixels(6);
            const int16_t bar = Constants::ui_pixels(12);
            const int width = area.width() - bar - gap;
            columns = static_cast<size_t>(std::max(1, (width + gap) / (cell + gap)));
            visible_rows = static_cast<size_t>(std::max(1, (area.height() + gap) / (cell + gap)));
            scroll.set_area({static_cast<int16_t>(area.r() - bar), area.r(), area.t(),
                static_cast<int16_t>(area.t() + std::min<int>(area.height(), visible_rows * (cell + gap) - gap))});
            scroll.set_extent(rows(), visible_rows);
        }

        // Keeps the selection and scroll position while they stay in range.
        void set_slots(const std::vector<Slot>& value)
        {
            slots = value;
            counts.clear();
            for (const auto& slot : slots)
                counts.emplace_back(Text::A11B, Text::LEFT, Text::WHITE, slot.count > 1 ? std::to_string(slot.count) : "");
            if (selection >= static_cast<int>(slots.size())) selection = -1;
            scroll.set_extent(rows(), visible_rows);
        }

        size_t size() const { return slots.size(); }
        int selected() const { return selection; }
        // Out-of-range indices clear the selection.
        void select(int index) { selection = index >= 0 && index < static_cast<int>(slots.size()) ? index : -1; }
        size_t first_row() const { return scroll.first(); }
        size_t column_count() const { return columns; }

        // Screen rectangle of a slot; empty when scrolled out or out of range.
        Rectangle<int16_t> slot_bounds(size_t index) const
        {
            const size_t row = index / columns, first = scroll.first();
            if (index >= slots.size() || row < first || row >= first + visible_rows) return {};
            const auto left = static_cast<int16_t>(area.l() + (index % columns) * (cell + gap));
            const auto top = static_cast<int16_t>(area.t() + (row - first) * (cell + gap));
            return {left, static_cast<int16_t>(left + cell), top, static_cast<int16_t>(top + cell)};
        }

        // Slot index under a screen point, or -1.
        int slot_at(Point<int16_t> pos) const
        {
            for (size_t i = scroll.first() * columns; i < slots.size(); ++i)
                if (slot_bounds(i).contains(pos)) return static_cast<int>(i);
            return -1;
        }

        // Scroll bar input; true when the cursor is on, or dragging, the bar.
        bool cursor(Point<int16_t> pos, bool down) { return scroll.cursor(pos, down); }
        void scroll_wheel(double yoffset) { scroll.scroll_wheel(yoffset); }
        // Back to the top with nothing selected.
        void reset()
        {
            scroll.reset();
            selection = -1;
        }

        void draw() const
        {
            for (size_t i = scroll.first() * columns; i < slots.size(); ++i)
            {
                const auto bounds = slot_bounds(i);
                if (bounds.empty()) break;
                draw_slot(bounds, slots[i].icon, counts[i], static_cast<int>(i) == selection);
            }
            scroll.draw();
        }

    private:
        size_t rows() const { return (slots.size() + columns - 1) / columns; }

        std::vector<Slot> slots;
        std::vector<Text> counts;
        PanelScroll scroll;
        Rectangle<int16_t> area;
        int16_t cell = 0;
        int16_t gap = 0;
        size_t columns = 1;
        size_t visible_rows = 1;
        int selection = -1;
    };
}
