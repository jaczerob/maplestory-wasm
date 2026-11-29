#pragma once

#include "../Components/Button.h"
#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace jrc::ShopLayout
{
    constexpr int16_t WIDTH = 800;
    constexpr int16_t HEIGHT = 600;

    inline Point<int16_t> panel_position(int16_t width, int16_t height)
    {
        if (Constants::touch_first())
        {
            const auto& usable = Constants::usable_ui();
            return {static_cast<int16_t>(usable.l() + std::max(0, (usable.width() - WIDTH) / 2)),
                    static_cast<int16_t>(usable.t() + std::max(0, (usable.height() - HEIGHT) / 2))};
        }
        return {static_cast<int16_t>((width - WIDTH) / 2),
                static_cast<int16_t>((height - HEIGHT) / 2 - Constants::VIEWYOFFSET)};
    }

    inline void pad_inside(Button& button, Rectangle<int16_t> cell)
    {
        if (!Constants::touch_first())
        {
            button.set_touch_padding({});
            return;
        }
        const auto art = button.bounds({});
        if (art.width() <= 0 || art.height() <= 0) return;
        const int target = Constants::ui_pixels(44);
        const auto horizontal = std::max(0, std::min({(target - art.width() + 1) / 2,
            art.l() - cell.l(), cell.r() - art.r()}));
        const auto vertical = std::max(0, std::min({(target - art.height() + 1) / 2,
            art.t() - cell.t(), cell.b() - art.b()}));
        button.set_touch_padding({static_cast<int16_t>(horizontal), static_cast<int16_t>(vertical)});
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

    // Top of an MTS listing row: the rows of ITC.img/Sell/backgrnd, drawn 101 px below the window top.
    constexpr int16_t mts_row_y(size_t index)
    {
        return static_cast<int16_t>(101 + index * 20);
    }
}
