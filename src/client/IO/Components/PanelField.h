#pragma once
#include "TextFit.h"
#include "Textfield.h"
#include "UIStyle.h"

#include "../../Constants.h"

#include <string>

namespace jrc
{
    // A single-line Textfield in a code-drawn box with a muted hint; the whole box takes presses.
    struct PanelField
    {
        Textfield input;
        Text hint;
        Rectangle<int16_t> box;

        PanelField() = default;
        PanelField(size_t limit, const std::string& hint_text)
            : input(Text::A12M, Text::LEFT, Text::SLATE, {}, limit), hint(Text::A12M, Text::LEFT, Text::WHITE, hint_text)
        {
            input.set_browser_input(Textfield::BrowserInput::Text);
            input.set_state(Textfield::NORMAL);
        }

        // Places the box (screen) and the one-line text bounds inside it, relative to parent; an empty box hides it.
        void place(const Rectangle<int16_t>& screen, Point<int16_t> parent)
        {
            box = screen;
            if (box.empty()) release();
            const int16_t pad = Constants::ui_pixels(10), line = Constants::ui_pixels(16);
            const int16_t top = static_cast<int16_t>(box.t() + (box.height() - line) / 2);
            const Point<int16_t> lt(static_cast<int16_t>(box.l() + pad), top);
            const Point<int16_t> rb(static_cast<int16_t>(box.r() - pad), static_cast<int16_t>(top + line));
            input.set_bounds(box.empty() ? Rectangle<int16_t>() : Rectangle<int16_t>(lt - parent, rb - parent));
            input.update(parent);
        }

        void draw(Point<int16_t> parent) const
        {
            if (box.empty()) return;
            UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
            if (focused()) UIStyle::draw_outline(box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
            input.draw(parent);
            if (input.get_text().empty() && !focused())
                draw_text_in(hint, Rectangle<int16_t>(static_cast<int16_t>(box.l() + Constants::ui_pixels(10)), box.r(),
                    box.t(), box.b()), Text::LEFT, UIStyle::TEXT_MUTED);
        }

        // Presses anywhere in the box reach the field; IDLE when the box is hidden or missed.
        Cursor::State cursor(bool down, Point<int16_t> pos)
        {
            if (box.empty()) return Cursor::IDLE;
            const auto text = input.get_bounds();
            const Point<int16_t> probe = box.contains(pos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : pos;
            return input.send_cursor(probe, down);
        }

        void update(Point<int16_t> parent) { input.update(parent); }
        bool focused() const { return input.get_state() == Textfield::FOCUSED; }
        void release() { if (focused()) input.set_state(Textfield::NORMAL); }
        const std::string& text() const { return input.get_text(); }
        void set_text(const std::string& value) { input.change_text(value); }
    };
}
