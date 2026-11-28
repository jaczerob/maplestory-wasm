#pragma once
#include "CharSelectLayout.h"

#include <array>

namespace jrc
{
    // Character creation rectangles in UI pixels, sized in units u = Constants::ui_zoom_for of the screen:
    // the back control and title at the top left; the preview on the ground line centred in the width left of
    // a 250 u appearance card pinned 8 u from the right and top; the gender toggle, name field and error line
    // under the preview; Create character at the bottom right.
    struct CharCreateLayout
    {
        using Rect = Rectangle<int16_t>;

        static constexpr size_t ROWS = 8, SWATCH_ROWS = 2;
        static constexpr double MARGIN = 8, CARD_WIDTH = 250, CREATE_HEIGHT = 34, PAD = 9, GAP = 5;
        static constexpr double HEADING = 14, SWATCH_ROW = 16, CAROUSEL_ROW = 18, LABEL = 36;
        static constexpr double SWATCH = 14, SWATCH_GAP = 4, ARROW = 14, ARROW_GAP = 4, INSET = 5;
        static constexpr double SHADOW_WIDTH = 56, TOGGLE_WIDTH = 24, TOGGLE_HEIGHT = 20, TOGGLE_GAP = 5;
        static constexpr double FIELD_WIDTH = 150, FIELD_HEIGHT = 24, ERROR_HEIGHT = 10;

        double unit = 1;
        Rect back, title, card, heading, random, reset, create;
        // Card rows: the skin and hair colour swatches, then the face, hair, top, bottom, shoes and weapon carousels.
        std::array<Rect, ROWS> rows;
        // The preview's centre x on the ground line, its shadow, the gender toggle, name field and error line.
        int16_t preview_x = 0, ground = 0;
        Rect shadow, male, female, name, error;

        // screen: the whole canvas; usable: the area inside safe-area insets, without the on-screen keyboard;
        // ground: the town's ground line (screen y).
        static CharCreateLayout compute(const Rect& screen, const Rect& usable, float ground)
        {
            CharCreateLayout layout;
            const double u = layout.unit = Constants::ui_zoom_for(screen.width(), screen.height());
            const auto R = CharSelectLayout::rect;
            CharSelectLayout::header(usable, u, layout.back, layout.title);
            layout.ground = static_cast<int16_t>(std::lround(ground));

            const double right = usable.r() - MARGIN * u, left = right - CARD_WIDTH * u, top = usable.t() + MARGIN * u;
            layout.create = R(left, usable.b() - (MARGIN + CREATE_HEIGHT) * u, CARD_WIDTH * u, CREATE_HEIGHT * u);

            const double inner_left = left + PAD * u, inner = (CARD_WIDTH - 2 * PAD) * u;
            layout.heading = R(inner_left, top + PAD * u, inner, HEADING * u);
            // Reset and Random end the heading row, right to left.
            const auto button = [&](double right_edge, double width) {
                return Rect(static_cast<int16_t>(std::lround(right_edge - width * u)),
                    static_cast<int16_t>(std::lround(right_edge)), layout.heading.t(), layout.heading.b());
            };
            layout.reset = button(layout.heading.r(), 30);
            layout.random = button(layout.reset.l() - 4 * u, 38);
            double y = top + (PAD + HEADING) * u;
            for (size_t i = 0; i < ROWS; ++i)
            {
                const double height = i < SWATCH_ROWS ? SWATCH_ROW : CAROUSEL_ROW;
                layout.rows[i] = R(inner_left, y + GAP * u, inner, height * u);
                y += (GAP + height) * u;
            }
            layout.card = R(left, top, CARD_WIDTH * u, y + PAD * u - top);

            // The preview stands centred between MARGIN and the card's margin, with its block under the ground.
            const double area_left = usable.l() + MARGIN * u, area_right = left - MARGIN * u;
            const double x = (area_left + area_right) / 2;
            layout.preview_x = static_cast<int16_t>(std::lround(x));
            layout.shadow = R(x - SHADOW_WIDTH / 2 * u, ground - 4 * u, SHADOW_WIDTH * u, 8 * u);
            const double toggle_top = ground + 6 * u;
            layout.male = R(x - (TOGGLE_WIDTH + TOGGLE_GAP / 2) * u, toggle_top, TOGGLE_WIDTH * u, TOGGLE_HEIGHT * u);
            layout.female = R(x + TOGGLE_GAP / 2 * u, toggle_top, TOGGLE_WIDTH * u, TOGGLE_HEIGHT * u);
            const double field = std::min(FIELD_WIDTH * u, area_right - area_left);
            layout.name = R(x - field / 2, layout.male.b() + 6 * u, field, FIELD_HEIGHT * u);
            const double error = area_right - area_left;
            layout.error = R(x - error / 2, layout.name.b() + 3 * u, error, ERROR_HEIGHT * u);
            return layout;
        }

        // Swatch i of a swatch row, after its label.
        Rect swatch(size_t row, size_t i) const
        {
            const double u = unit, l = rows[row].l() + (LABEL + 4 + i * (SWATCH + SWATCH_GAP)) * u;
            return CharSelectLayout::rect(l, rows[row].t() + (rows[row].height() - SWATCH * u) / 2, SWATCH * u, SWATCH * u);
        }

        // A carousel row's previous (next = false) or next arrow at its right end.
        Rect arrow(size_t row, bool next) const
        {
            const double u = unit, r = rows[row].r() - INSET * u - (next ? 0 : (ARROW + ARROW_GAP) * u);
            return CharSelectLayout::rect(r - ARROW * u, rows[row].t() + (rows[row].height() - 12 * u) / 2,
                ARROW * u, 12 * u);
        }

        // A carousel row's item name, between its label and arrows.
        Rect item(size_t row) const
        {
            const double u = unit;
            const Rect& r = rows[row];
            return CharSelectLayout::rect(r.l() + (INSET + LABEL + 4) * u, r.t(),
                arrow(row, false).l() - r.l() - (INSET + LABEL + 8) * u, r.height());
        }
    };
}
