#pragma once
#include "PanelShell.h"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace jrc
{
    // A single choice drawn as a grid of equal BUTTON cells: the chosen cell is PRIMARY, the others SECONDARY.
    // The cells live in the owner's buttons under consecutive IDs from first; hidden cells leave the grid.
    class ChoiceGrid
    {
    public:
        using Buttons = std::map<uint16_t, std::unique_ptr<Button>>;

        ChoiceGrid(Buttons& owner, uint16_t first_id, const std::vector<std::string>& labels)
            : buttons(owner), first(first_id), count(labels.size())
        {
            for (size_t i = 0; i < count; ++i)
                buttons[id(i)] = std::make_unique<PanelButton>(PanelButton::BUTTON, labels[i], PanelButton::SECONDARY);
            select(0);
        }

        uint16_t id(size_t index) const { return static_cast<uint16_t>(first + index); }
        // Index of a cell's button ID, or -1.
        int index(uint16_t button_id) const
        {
            return button_id >= first && button_id < first + count ? button_id - first : -1;
        }
        size_t selected() const { return chosen; }
        size_t size() const { return count; }

        // Out-of-range indices are ignored.
        void select(size_t index)
        {
            if (index >= count) return;
            chosen = index;
            for (size_t i = 0; i < count; ++i) cell(i).set_variant(i == chosen ? PanelButton::PRIMARY : PanelButton::SECONDARY);
        }

        void show(size_t index, bool shown) { if (index < count) cell(index).set_active(shown); }
        bool shown(size_t index) const { return index < count && buttons.at(id(index))->is_active(); }

        // Rows needed for the shown cells at columns per row.
        int rows(int columns) const
        {
            int cells = 0;
            for (size_t i = 0; i < count; ++i) cells += shown(i);
            return (cells + std::max(columns, 1) - 1) / std::max(columns, 1);
        }

        // Fills rows of columns cells, row tall with gap between, from the top of area (screen); returns the bottom.
        int place(const Rectangle<int16_t>& area, int columns, int row, int gap, Point<int16_t> parent)
        {
            columns = std::max(columns, 1);
            const int wide = std::max(0, (area.width() - (columns - 1) * gap) / columns);
            int slot = 0;
            for (size_t i = 0; i < count; ++i)
            {
                if (!shown(i)) continue;
                const int l = area.l() + slot % columns * (wide + gap), t = area.t() + slot / columns * (row + gap);
                const Point<int16_t> lt(static_cast<int16_t>(l), static_cast<int16_t>(t));
                const Point<int16_t> rb(static_cast<int16_t>(l + wide), static_cast<int16_t>(t + row));
                cell(i).set_area({lt - parent, rb - parent});
                ++slot;
            }
            const int used = rows(columns);
            return area.t() + used * row + std::max(0, used - 1) * gap;
        }

    private:
        PanelButton& cell(size_t index) const { return static_cast<PanelButton&>(*buttons.at(id(index))); }

        Buttons& buttons;
        uint16_t first;
        size_t count;
        size_t chosen = 0;
    };
}
