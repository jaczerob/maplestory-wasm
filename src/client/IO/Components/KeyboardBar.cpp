#include "KeyboardBar.h"

#include "Textfield.h"
#include "TextFit.h"
#include "UIStyle.h"

namespace jrc
{
    void KeyboardBar::draw(const Rect& screen, double u, const Textfield& input, const Text& hint,
        const Text& error_label) const
    {
        const auto U = [u](double units) { return static_cast<int16_t>(std::lround(units * u)); };
        UIStyle::draw_rounded(screen, 0, UIStyle::BACKDROP);
        UIStyle::draw_rounded(bar, 0, UIStyle::BODY);
        UIStyle::draw_rounded(field, U(5), UIStyle::WELL);
        if (input.get_state() == Textfield::FOCUSED)
            UIStyle::draw_outline(field, U(5), std::max<int16_t>(1, U(1)), UIStyle::STEEL);
        if (input.empty())
            draw_text_in(hint, {static_cast<int16_t>(field.l() + U(7)), field.r(), field.t(), field.b()}, Text::LEFT);
        input.draw({});
        if (!error.empty()) draw_text_in(error_label, error, Text::LEFT, UIStyle::ORANGE_EDGE);
    }
}
