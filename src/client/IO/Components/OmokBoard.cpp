#include "OmokBoard.h"

#include "UIStyle.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        Color faded(const Color& color, float opacity) { return {color.r(), color.g(), color.b(), color.a() * opacity}; }
    }

    void OmokBoard::set_area(const Rect& area)
    {
        cell = static_cast<int16_t>(std::max(0, std::min<int>(area.width(), area.height()) / SIZE));
        const int side = cell * SIZE;
        const int l = area.l() + (area.width() - side) / 2, t = area.t() + (area.height() - side) / 2;
        board = make_rect(l, l + side, t, t + side);
    }

    Rect OmokBoard::cell_bounds(uint32_t index) const
    {
        if (board.empty() || index >= static_cast<uint32_t>(SIZE * SIZE)) return {};
        const int l = board.l() + static_cast<int>(index % SIZE) * cell, t = board.t() + static_cast<int>(index / SIZE) * cell;
        return make_rect(l, l + cell, t, t + cell);
    }

    std::optional<uint32_t> OmokBoard::cell_at(Point<int16_t> point) const
    {
        if (board.empty() || !board.contains(point)) return std::nullopt;
        const int x = std::min(SIZE - 1, (point.x() - board.l()) / cell), y = std::min(SIZE - 1, (point.y() - board.t()) / cell);
        return static_cast<uint32_t>(y * SIZE + x);
    }

    void OmokBoard::draw(const std::vector<uint8_t>& cells, std::optional<uint32_t> hovered, uint8_t preview) const
    {
        if (board.empty()) return;
        UIStyle::draw_rounded(board, UIStyle::SLOT_RADIUS, UIStyle::shade(UIStyle::SELECTED, 0.55f));
        const int line = std::max(1, cell / 20), first = cell / 2, last = board.width() - cell + cell / 2;
        for (int i = 0; i < SIZE; ++i)
        {
            const int at = i * cell + cell / 2;
            UIStyle::draw_rounded(make_rect(board.l() + first, board.l() + last + line, board.t() + at, board.t() + at + line), 0,
                UIStyle::TEXT_MUTED);
            UIStyle::draw_rounded(make_rect(board.l() + at, board.l() + at + line, board.t() + first, board.t() + last + line), 0,
                UIStyle::TEXT_MUTED);
        }
        const int inset = std::max(1, cell / 10);
        const auto stone = [this, inset](uint32_t index) {
            const auto box = cell_bounds(index);
            return make_rect(box.l() + inset, box.r() - inset, box.t() + inset, box.b() - inset);
        };
        for (size_t i = 0; i < std::min(cells.size(), static_cast<size_t>(SIZE * SIZE)); ++i)
            if (cells[i] == OWNER || cells[i] == GUEST) draw_stone(stone(static_cast<uint32_t>(i)), cells[i]);
        if (hovered && preview != EMPTY && *hovered < cells.size() && cells[*hovered] == EMPTY)
            draw_stone(stone(*hovered), preview, 0.45f);
    }

    void OmokBoard::draw_stone(const Rect& bounds, uint8_t seat, float opacity)
    {
        if (bounds.empty()) return;
        if (seat == OWNER)
        {
            UIStyle::draw_circle(bounds, faded(UIStyle::TEXT, opacity));
        }
        else if (seat == GUEST)
        {
            UIStyle::draw_circle(bounds, faded(UIStyle::CARD, opacity));
            UIStyle::draw_ring(bounds, 1, faded(UIStyle::TEXT_MUTED, opacity));
        }
    }
}
