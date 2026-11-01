#pragma once

#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <cstddef>
#include <cstdint>

namespace jrc::ShopLayout
{
    constexpr int16_t WIDTH = 800;
    constexpr int16_t HEIGHT = 600;

    inline Point<int16_t> panel_position(int16_t width, int16_t height)
    {
        return {static_cast<int16_t>((width - WIDTH) / 2),
                static_cast<int16_t>((height - HEIGHT) / 2 - Constants::VIEWYOFFSET)};
    }

    inline Point<int16_t> card_position(size_t index)
    {
        return {static_cast<int16_t>(index % 2 ? 482 : 276),
                static_cast<int16_t>(98 + (index / 2) * 81)};
    }

    inline Rectangle<int16_t> card_bounds(size_t index, Point<int16_t> size)
    {
        const auto position = card_position(index);
        return {position, position + size};
    }

    template<class Available>
    inline int card_at(Point<int16_t> position, Point<int16_t> size, Available available)
    {
        for (size_t i = 0; i < 10; ++i)
        {
            const auto bounds = card_bounds(i, size);
            if (position.x() >= bounds.l() && position.x() < bounds.r() &&
                position.y() >= bounds.t() && position.y() < bounds.b())
                return available(i) ? static_cast<int>(i) : -1;
        }
        return -1;
    }

    inline Point<int16_t> bestseller_position(size_t index)
    {
        return {735, static_cast<int16_t>(156 + index * 70)};
    }

    template<class Available>
    inline int bestseller_at(Point<int16_t> position, Available available)
    {
        for (size_t i = 0; i < 5; ++i)
        {
            const auto top = static_cast<int16_t>(156 + i * 70);
            if (position.x() >= 690 && position.x() < 780 &&
                position.y() >= top && position.y() < top + 64)
                return available(i) ? static_cast<int>(i) : -1;
        }
        return -1;
    }

    inline int16_t mts_row_y(size_t index)
    {
        return static_cast<int16_t>(156 + index * 23);
    }
}
