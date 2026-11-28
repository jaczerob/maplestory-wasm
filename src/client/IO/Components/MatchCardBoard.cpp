#include "MatchCardBoard.h"

#include "TextFit.h"
#include "UIStyle.h"

#include <algorithm>
#include <string>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;
        using Tally = std::array<int, 256>;

        // Cards narrower than this draw no board.
        constexpr int MIN_WIDTH = 6;

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Visible cards per face; a face shown twice is a matched pair.
        Tally tally(const std::vector<uint8_t>& cells)
        {
            Tally shown{};
            for (const auto face : cells) ++shown[face];
            return shown;
        }
    }

    std::pair<int, int> MatchCardBoard::grid(size_t count)
    {
        if (!count) return {0, 0};
        int columns = 2;
        while (static_cast<size_t>(columns * (columns - 1)) < count) ++columns;
        return {columns, static_cast<int>((count + columns - 1) / columns)};
    }

    bool MatchCardBoard::flippable(const std::vector<uint8_t>& cells, uint32_t slot)
    {
        if (slot >= cells.size()) return false;
        if (cells[slot] == FACE_DOWN) return true;
        const auto shown = tally(cells);
        const auto unmatched = std::count_if(cells.begin(), cells.end(),
            [&shown](uint8_t face) { return face != FACE_DOWN && shown[face] == 1; });
        return shown[cells[slot]] == 1 && unmatched == 2;
    }

    void MatchCardBoard::draw_back(const Rect& bounds)
    {
        if (bounds.empty()) return;
        UIStyle::draw_rounded(bounds, UIStyle::SLOT_RADIUS, UIStyle::STEEL);
        const int inset = std::max(2, bounds.width() / 8);
        UIStyle::draw_outline(make_rect(bounds.l() + inset, bounds.r() - inset, bounds.t() + inset, bounds.b() - inset),
            UIStyle::KEY_RADIUS, 1, UIStyle::shade(UIStyle::STEEL, 0.5f));
    }

    MatchCardBoard::MatchCardBoard()
    {
        for (size_t face = 1; face <= FACES; ++face)
            faces[face] = Text(Text::A13B, Text::LEFT, Text::WHITE, std::to_string(face));
    }

    void MatchCardBoard::set_area(const Rect& area, size_t cards)
    {
        const auto [cols, rows] = grid(cards);
        count = cards;
        columns = cols;
        board = {};
        width = height = gap = 0;
        if (!cards || area.empty()) return;
        // A card is 6 units wide and 8 tall with 1 unit between cards.
        const int unit = std::min(area.width() / (7 * columns - 1), area.height() / (9 * rows - 1));
        if (6 * unit < MIN_WIDTH) return;
        width = 6 * unit;
        height = 8 * unit;
        gap = unit;
        const int w = columns * width + (columns - 1) * gap, h = rows * height + (rows - 1) * gap;
        const int l = area.l() + (area.width() - w) / 2, t = area.t() + (area.height() - h) / 2;
        board = make_rect(l, l + w, t, t + h);
    }

    Rect MatchCardBoard::card_bounds(uint32_t slot) const
    {
        if (board.empty() || slot >= count) return {};
        const int l = board.l() + static_cast<int>(slot) % columns * (width + gap);
        const int t = board.t() + static_cast<int>(slot) / columns * (height + gap);
        return make_rect(l, l + width, t, t + height);
    }

    std::optional<uint32_t> MatchCardBoard::slot_at(Point<int16_t> point) const
    {
        for (uint32_t slot = 0; slot < count; ++slot)
            if (card_bounds(slot).contains(point)) return slot;
        return std::nullopt;
    }

    void MatchCardBoard::draw(const std::vector<uint8_t>& cells, std::optional<uint32_t> hovered) const
    {
        if (board.empty()) return;
        const auto shown = tally(cells);
        for (uint32_t slot = 0; slot < std::min(count, cells.size()); ++slot)
        {
            const auto card = card_bounds(slot);
            const uint8_t face = cells[slot];
            if (face == FACE_DOWN) draw_back(card);
            else
            {
                const bool matched = shown[face] > 1;
                UIStyle::draw_rounded(card, UIStyle::SLOT_RADIUS, matched ? UIStyle::WELL : UIStyle::CARD);
                UIStyle::draw_outline(card, UIStyle::SLOT_RADIUS, 1, UIStyle::DIVIDER);
                if (face <= FACES)
                    draw_text_in(faces[face], card, Text::CENTER, matched ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
            }
            if (hovered == slot) UIStyle::draw_outline(card, UIStyle::SLOT_RADIUS, 2, UIStyle::ORANGE);
        }
    }
}
