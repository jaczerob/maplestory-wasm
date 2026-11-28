#pragma once
#include "CharSelectLayout.h"

namespace jrc
{
    class Text;
    class Textfield;

    // The input bar docked above the on-screen keyboard (Constants::keyboard_open). The screen stays put under a
    // dim; its focused field and action button move into one bar across the bottom of usable. Sizes in u.
    struct KeyboardBar
    {
        using Rect = Rectangle<int16_t>;

        static constexpr double PAD = 6, FIELD = 24, GAP = 6, LINE = 10, LINE_GAP = 3, CONTENT = 400, LABEL = 12;

        // The bar spans the screen; the error line, field and button sit inside usable. All empty while hidden.
        Rect bar, error, field, button;

        // usable: the area above the keyboard; u: the screen's unit; button: the action's width in u;
        // error reserves a line above the field. The field row keeps to usable's bottom on any height.
        static KeyboardBar compute(const Rect& screen, const Rect& usable, double u, double button, bool error)
        {
            const auto R = CharSelectLayout::rect;
            const double width = std::min(usable.width() - 2 * PAD * u, CONTENT * u);
            const double left = usable.l() + (usable.width() - width) / 2;
            const double row = usable.b() - (PAD + FIELD) * u;
            const double top = row - (error ? LINE + LINE_GAP : 0) * u - PAD * u;

            KeyboardBar layout;
            layout.bar = Rect(screen.l(), screen.r(), static_cast<int16_t>(std::lround(top)), usable.b());
            layout.button = R(left + width - button * u, row, button * u, FIELD * u);
            layout.field = R(left, row, width - (button + GAP) * u, FIELD * u);
            if (error) layout.error = R(left, row - (LINE + LINE_GAP) * u, width, LINE * u);
            return layout;
        }

        bool shown() const { return !bar.empty(); }

        // Dims screen and draws the bar: input in the login field look (hint while empty) and error_label.
        // input's bounds are screen coordinates.
        void draw(const Rect& screen, double u, const Textfield& input, const Text& hint,
            const Text& error_label) const;
    };
}
