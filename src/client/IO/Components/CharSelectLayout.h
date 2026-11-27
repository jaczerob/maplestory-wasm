#pragma once
#include "../../Constants.h"
#include "../../Template/Rectangle.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace jrc
{
    // Character select rectangles in UI pixels. Sizes are in units u = Constants::ui_zoom_for of the screen:
    // a back control and title at the top left, a 172 u info card and Start button pinned 8 u from the right,
    // and the slots spread over the width left of the card on the town's ground line.
    struct CharSelectLayout
    {
        using Rect = Rectangle<int16_t>;

        static constexpr double MARGIN = 8, CARD_WIDTH = 172, START_HEIGHT = 34, MIN_SLOT = 80;
        static constexpr double CARD_PAD = 10, GAP = 6, CHIP_GAP = 4, CHIP_HEIGHT = 20;
        static constexpr size_t CHIP_COLUMNS = 5;
        // Card height without chip rows: padding, level, name, job, stats, label, note, rank row (gaps included).
        static constexpr double CONTENT = 2 * CARD_PAD + (15 + 18 + 11 + 27 + 8 + 9) + 7 * GAP - CHIP_GAP + 10;

        double unit = 1;
        Rect back, title, pill, card, start;
        // Card rows: level, name, job, the four stat cells, the "Channel" label, one chip per channel,
        // the rejection note, and the rank and Delete row.
        Rect level, name, job, label, note, rank, remove;
        std::vector<Rect> stats, chips;
        // Visible slots' centre x on the ground line, how many fit side by side, and the page arrows (empty with one page).
        std::vector<int16_t> slots;
        size_t per_page = 1;
        Rect page_left, page_right;
        int16_t ground = 0;

        // l, t, w and h rounded to UI pixels.
        static Rect rect(double l, double t, double w, double h)
        {
            return Rect(static_cast<int16_t>(std::lround(l)), static_cast<int16_t>(std::lround(l + w)),
                static_cast<int16_t>(std::lround(t)), static_cast<int16_t>(std::lround(t + h)));
        }

        // The entry screens' back control and title at the top left of usable.
        static void header(const Rect& usable, double u, Rect& back, Rect& title)
        {
            back = rect(usable.l() + 4 * u, usable.t() + 5 * u, 22 * u, 22 * u);
            title = rect(back.r() + 2 * u, usable.t() + 5 * u, 200 * u, 22 * u);
        }

        // screen: the whole canvas; usable: the area inside safe-area insets. total: all slots, shown per_page at a
        // time from page; channels: chips in the card; ground: the town's ground line (screen y).
        static CharSelectLayout compute(const Rect& screen, const Rect& usable, size_t total, size_t page,
            size_t channels, float ground)
        {
            CharSelectLayout layout;
            const double u = layout.unit = Constants::ui_zoom_for(screen.width(), screen.height());
            const auto R = rect;
            layout.ground = static_cast<int16_t>(std::lround(ground));

            header(usable, u, layout.back, layout.title);
            layout.pill = R(screen.l(), usable.t(), screen.width(), 15 * u);

            const double right = usable.r() - MARGIN * u, left = right - CARD_WIDTH * u;
            layout.start = R(left, usable.b() - (MARGIN + START_HEIGHT) * u, CARD_WIDTH * u, START_HEIGHT * u);
            // The card hugs its rows from the top; chips take more columns when their rows would reach Start.
            const double top = usable.t() + MARGIN * u, limit = layout.start.t() - GAP * u;
            const auto chip_rows = [channels](size_t columns) { return (channels + columns - 1) / columns; };
            const auto height = [&](size_t columns) { return (CONTENT + chip_rows(columns) * (CHIP_HEIGHT + CHIP_GAP)) * u; };
            size_t columns = std::clamp<size_t>(channels, 1, CHIP_COLUMNS);
            while (columns < channels && top + height(columns) > limit)
                ++columns;
            layout.card = R(left, top, CARD_WIDTH * u, height(columns));

            // Card rows from the top, CARD_PAD inside it.
            const double inner_left = left + CARD_PAD * u, inner = (CARD_WIDTH - 2 * CARD_PAD) * u;
            double y = top + CARD_PAD * u;
            const auto row = [&](double height) {
                const Rect rect = R(inner_left, y, inner, height * u);
                y += (height + GAP) * u;
                return rect;
            };
            layout.level = row(15);
            layout.name = row(18);
            layout.job = row(11);
            const double cell = (inner - 3 * u) / 2;
            for (int i = 0; i < 4; ++i)
                layout.stats.push_back(R(inner_left + (i % 2) * (cell + 3 * u), y + (i / 2) * 15 * u, cell, 12 * u));
            y += (27 + GAP) * u;
            layout.label = row(8);

            const double chip = (inner - (columns - 1) * CHIP_GAP * u) / columns;
            for (size_t i = 0; i < channels; ++i)
                layout.chips.push_back(R(inner_left + (i % columns) * (chip + CHIP_GAP * u),
                    y + (i / columns) * (CHIP_HEIGHT + CHIP_GAP) * u, chip, CHIP_HEIGHT * u));
            y += (chip_rows(columns) * (CHIP_HEIGHT + CHIP_GAP) - CHIP_GAP + GAP) * u;
            layout.note = row(9);
            layout.rank = R(inner_left, y, inner / 2, 10 * u);
            layout.remove = R(inner_left + inner / 2, y, inner / 2, 10 * u);

            // Slot i of n centres at left + area * (2i + 1) / 2n, where the area spans MARGIN to the card's margin.
            const double area_left = usable.l() + MARGIN * u, area = left - MARGIN * u - area_left;
            layout.per_page = std::max<size_t>(1, static_cast<size_t>(area / (MIN_SLOT * u)));
            const size_t first = std::min(page * layout.per_page, total);
            const size_t n = std::min(total - first, layout.per_page);
            for (size_t i = 0; i < n; ++i)
                layout.slots.push_back(static_cast<int16_t>(std::lround(area_left + area * (2 * i + 1) / (2 * n))));
            if (total > layout.per_page)
            {
                const double top = ground - 50 * u;
                layout.page_left = R(area_left - 4 * u, top, 22 * u, 22 * u);
                layout.page_right = R(area_left + area - 18 * u, top, 22 * u, 22 * u);
            }
            return layout;
        }
    };
}
