#pragma once
#include "../../Template/Rectangle.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace jrc
{
    // Code-drawn 15x15 Omok board: a light card with grid lines through the cell centres, owner stones dark and
    // guest stones light. Cells are row-major, y * 15 + x.
    class OmokBoard
    {
    public:
        static constexpr int SIZE = 15;
        static constexpr uint8_t EMPTY = 0, OWNER = 1, GUEST = 2;

        // Fits the largest whole-cell square into area, centred.
        void set_area(const Rectangle<int16_t>& area);
        Rectangle<int16_t> bounds() const { return board; }
        Rectangle<int16_t> cell_bounds(uint32_t cell) const;
        std::optional<uint32_t> cell_at(Point<int16_t> point) const;
        // cells holds EMPTY, OWNER or GUEST per cell; a preview seat draws a faint stone at the hovered cell.
        void draw(const std::vector<uint8_t>& cells, std::optional<uint32_t> hovered = {}, uint8_t preview = EMPTY) const;

        // One stone of a seat filling bounds, such as a seat plate's marker.
        static void draw_stone(const Rectangle<int16_t>& bounds, uint8_t seat, float opacity = 1);

    private:
        Rectangle<int16_t> board;
        int16_t cell = 0;
    };
}
