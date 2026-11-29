#ifdef KITTY_TYPED_GAME
#include "UIReport.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Report.h"
#include "../../Util/Misc.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics.
        constexpr double GAP = 8;
        constexpr double NOTE = 20;
        constexpr const char* IDLE = "Costs 300 mesos. Recent map chat is attached.";

        int16_t px(double css) { return Constants::ui_pixels(css); }
        // Row height: 36 CSS px, 44 on touch.
        double row() { return Constants::touch_first() ? 44 : 36; }

        Rectangle<int16_t> make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    UIReport::UIReport(std::string character)
        : UINotice("Report " + character, {}), name(std::move(character)),
          reason(buttons, FIRST_REASON, std::vector<std::string>(report::REASONS.begin(), report::REASONS.end())),
          description(report::TEXT_LIMIT, "Details (optional)"), message(IDLE), note(Text::A12M, Text::CENTER, Text::WHITE)
    {
        set_buttons(SEND, "Report", CANCEL, "Cancel");
        description.input.set_enter_callback([this](std::string) { submit(); });
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    // Reasons fill two rows of three, or one row where two do not fit; the description and the status line follow.
    void UIReport::update_screen(int16_t width, int16_t height)
    {
        int columns = 0;
        for (const int fit : {3, static_cast<int>(reason.size())})
        {
            columns = fit;
            const int rows = reason.rows(columns) + 1;
            set_content_height(static_cast<int16_t>(rows * row() + rows * GAP + NOTE));
            UINotice::update_screen(width, height);
            if (content().t() >= frame().body.t()) break;
        }
        const auto area = content();
        const int gap = px(GAP), tall = px(row());
        const int bottom = reason.place(area, columns, tall, gap, position);
        description.place(make_rect(area.l(), area.r(), bottom + gap, bottom + gap + tall), position);
        note_area = make_rect(area.l(), area.r(), bottom + 2 * gap + tall, area.b());
        refresh();
    }

    void UIReport::update()
    {
        UIElement::update();
        description.update(position);
    }

    void UIReport::draw(float alpha) const
    {
        UINotice::draw(alpha);
        description.draw(position);
        draw_text_in(note, note_area, Text::CENTER, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    UIElement::CursorResult UIReport::send_window_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        if (const auto state = description.cursor(pressed, cursorpos); state != Cursor::IDLE) return {state, true};
        return UIWindow::send_window_cursor(pressed, cursorpos);
    }

    void UIReport::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed) return;
        if (escape) close();
        else if (keycode == KeyAction::RETURN) submit();
    }

    Button::State UIReport::button_pressed(uint16_t id)
    {
        if (const int index = reason.index(id); index >= 0)
        {
            reason.select(static_cast<size_t>(index));
            return Button::NORMAL;
        }
        switch (id)
        {
        case SEND:
            submit();
            return buttons.at(SEND)->get_state();
        case CANCEL:
            close();
            return Button::PRESSED;
        default:
            return UINotice::button_pressed(id);
        }
    }

    void UIReport::dismiss()
    {
        close();
    }

    void UIReport::answered(const std::string& text, bool accepted)
    {
        if (!waiting) return;
        waiting = false;
        if (accepted) return close();
        refused = true;
        message = text;
        refresh();
    }

    void UIReport::submit()
    {
        if (!active || waiting) return;
        const auto details = string_format::trim(description.text());
        waiting = report::send(name, static_cast<uint32_t>(reason.selected()), details) != 0;
        refused = !waiting;
        message = waiting ? "Sending the report..." : report::UNSENT;
        refresh();
    }

    void UIReport::close()
    {
        description.release();
        UI::get().remove_textfield();
        active = false;
    }

    void UIReport::refresh()
    {
        static_cast<PanelButton&>(*buttons.at(SEND)).set_enabled(!waiting);
        note.change_text(message);
        fit_text(note, note_area.width());
    }
}
#endif
