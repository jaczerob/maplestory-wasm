#ifdef KITTY_TYPED_GAME
#include "UIGmTools.h"

#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/GmTools.h"
#include "../../Util/Misc.h"

#include <algorithm>
#include <vector>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics.
        constexpr double GAP = 8;
        constexpr double NOTE = 20;
        constexpr double CELL = 80;

        int16_t px(double css) { return Constants::ui_pixels(css); }
        // Row height: 36 CSS px, 44 on touch.
        double row() { return Constants::touch_first() ? 44 : 36; }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        template <size_t N>
        std::vector<std::string> labels(const std::array<const char*, N>& texts)
        {
            return std::vector<std::string>(texts.begin(), texts.end());
        }

        std::vector<std::string> command_names()
        {
            std::vector<std::string> names;
            for (const auto& command : gm_tools::COMMANDS) names.emplace_back(command.name);
            return names;
        }

        bool allowed(size_t command) { return gm_tools::level() >= gm_tools::COMMANDS[command].level; }
    }

    UIGmTools::UIGmTools()
        : UIPanel("GM Tools", {"Commands", "Notice"}), commands(buttons, FIRST_COMMAND, command_names()),
          styles(buttons, FIRST_STYLE, labels(gm_tools::STYLES)), scope(labels(gm_tools::SCOPES)),
          arguments(gm_tools::ARGUMENT_LIMIT, {}), text(gm_tools::NOTICE_LIMIT, "Notice text"),
          note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_RUN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Run");
        buttons[BT_SEND] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Send");
        arguments.input.set_enter_callback([this](std::string) { run(); });
        text.input.set_enter_callback([this](std::string) { announce(); });
        sync_level();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIGmTools::sync_level()
    {
        size_t chosen = commands.selected();
        if (!allowed(chosen)) chosen = 0;
        choose(chosen);
    }

    void UIGmTools::choose(size_t command)
    {
        // Another command's arguments do not carry over; reselecting the same command keeps them.
        if (command != commands.selected()) arguments.set_text({});
        commands.select(command);
        const auto& chosen = gm_tools::COMMANDS[commands.selected()];
        arguments.hint.change_text(std::string(chosen.name) + " " + chosen.usage);
    }

    // Commands: the command grid, then the argument field with Run. Notice: the audience, the style grid in two
    // rows when they fit (else one), then the text field with Send. The status line closes both.
    void UIGmTools::layout_content()
    {
        const auto area = content();
        const int gap = px(GAP), tall = px(row()), line = px(NOTE);
        const bool notice = selected_tab() == NOTICE;
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        for (size_t i = 0; i < commands.size(); ++i) commands.show(i, !notice && allowed(i));
        for (size_t i = 0; i < styles.size(); ++i) styles.show(i, notice);
        buttons.at(BT_RUN)->set_active(!notice);
        buttons.at(BT_SEND)->set_active(notice);

        int bottom = area.t();
        if (notice)
        {
            scope.set_area(make_rect(area.l(), area.r(), area.t(), area.t() + tall));
            const int columns = area.height() >= 4 * tall + 4 * gap + line ? 4 : 7;
            bottom = styles.place(make_rect(area.l(), area.r(), area.t() + tall + gap, area.b()), columns, tall, gap, position);
        }
        else
        {
            scope.set_area({});
            bottom = commands.place(area, std::clamp(area.width() / px(CELL), 3, 6), tall, gap, position);
        }
        auto& action = static_cast<PanelButton&>(*buttons.at(notice ? BT_SEND : BT_RUN));
        const int top = bottom + gap, right = area.r() - action.natural_width();
        action.set_area(rel(make_rect(right, area.r(), top, top + tall)));
        (notice ? text : arguments).place(make_rect(area.l(), right - gap, top, top + tall), position);
        (notice ? arguments : text).place({}, position);
        note_area = make_rect(area.l(), area.r(), top + tall + gap, top + tall + gap + line);
        refresh();
    }

    void UIGmTools::update()
    {
        UIPanel::update();
        arguments.update(position);
        text.update(position);
    }

    void UIGmTools::draw_content(float) const
    {
        if (selected_tab() == NOTICE)
        {
            scope.draw();
            text.draw(position);
        }
        else
        {
            arguments.draw(position);
        }
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    void UIGmTools::tab_changed(size_t)
    {
        release_focus();
        layout_content();
    }

    UIElement::CursorResult UIGmTools::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        const bool notice = selected_tab() == NOTICE;
        if (const auto state = (notice ? text : arguments).cursor(down, cursorpos); state != Cursor::IDLE)
            return {state, true};
        if (const int segment = notice ? scope.segment_at(cursorpos) : -1; segment >= 0)
        {
            if (down) scope.select(static_cast<size_t>(segment));
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    void UIGmTools::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN)
            selected_tab() == NOTICE ? announce() : run();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    Button::State UIGmTools::button_pressed(uint16_t id)
    {
        if (const int index = commands.index(id); index >= 0) choose(static_cast<size_t>(index));
        else if (const int style = styles.index(id); style >= 0) styles.select(static_cast<size_t>(style));
        else if (id == BT_RUN) run();
        else if (id == BT_SEND) announce();
        return buttons.at(id)->get_state();
    }

    void UIGmTools::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release_focus();
        if (!active) return;
        sync_level();
        layout_content();
    }

    void UIGmTools::close()
    {
        release_focus();
        UIPanel::close();
    }

    void UIGmTools::release_focus()
    {
        arguments.release();
        text.release();
    }

    void UIGmTools::run()
    {
        if (!active || waiting) return;
        const auto& command = gm_tools::COMMANDS[commands.selected()];
        sent(gm_tools::run(command.name, string_format::trim(arguments.text())), "Running the command...");
    }

    void UIGmTools::announce()
    {
        if (!active || waiting) return;
        const auto line = string_format::trim(text.text());
        if (line.empty())
        {
            refused = true;
            message = "Enter the notice text.";
            return refresh();
        }
        sent(gm_tools::notice(scope.selected(), styles.selected(), line), "Sending the notice...");
    }

    void UIGmTools::sent(uint64_t request, const char* sending)
    {
        waiting = request != 0;
        refused = !waiting;
        message = waiting ? sending : gm_tools::UNSENT;
        refresh();
    }

    void UIGmTools::answered(const std::string& result, bool completed)
    {
        if (!waiting) return;
        waiting = false;
        refused = !completed;
        message = result;
        refresh();
    }

    void UIGmTools::refresh()
    {
        for (const auto id : {BT_RUN, BT_SEND}) static_cast<PanelButton&>(*buttons.at(id)).set_enabled(!waiting);
        note.change_text(message);
        fit_text(note, note_area.width());
    }
}
#endif
