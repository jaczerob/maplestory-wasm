#pragma once
#include "../../Graphics/Text.h"
#include "../../Template/Rectangle.h"

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace jrc
{
    // Code-drawn Match Cards grid. Cells hold one byte per slot, row-major: 0 face down, else the face 1-15,
    // drawn as its number. Matched pairs are muted; a hovered card the mover may turn is outlined.
    class MatchCardBoard
    {
    public:
        static constexpr uint8_t FACE_DOWN = 0, FACES = 15;

        // Columns and rows for count cards: 12 as 4x3, 20 as 5x4, 30 as 6x5.
        static std::pair<int, int> grid(size_t count);
        // A face-down card, or one of the last unmatched pair, which the server turns back on the next flip.
        static bool flippable(const std::vector<uint8_t>& cells, uint32_t slot);
        // One card back filling bounds, such as a seat plate's marker.
        static void draw_back(const Rectangle<int16_t>& bounds);

        MatchCardBoard();

        // Fits the grid for count 3:4 cards into area, centred.
        void set_area(const Rectangle<int16_t>& area, size_t count);
        Rectangle<int16_t> bounds() const { return board; }
        Rectangle<int16_t> card_bounds(uint32_t slot) const;
        std::optional<uint32_t> slot_at(Point<int16_t> point) const;
        void draw(const std::vector<uint8_t>& cells, std::optional<uint32_t> hovered = {}) const;

    private:
        std::array<Text, FACES + 1> faces;
        Rectangle<int16_t> board;
        size_t count = 0;
        int columns = 0, width = 0, height = 0, gap = 0;
    };
}
