#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/ChoiceGrid.h"
#include "../Components/PanelControls.h"
#include "../Components/PanelField.h"
#include "../Components/PanelShell.h"

#include <string>

namespace jrc
{
    // GM panel, offered while gm_tools::shown(). Commands: a grid of the commands the owner's GM level allows, an
    // argument field hinted with the chosen command's usage, and Run (RunAdminCommand). Notice: the audience, a
    // style grid, the text field and Send (SendAdminChat). One command at a time; its outcome fills the status line.
    class UIGmTools : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::GMTOOLS;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        enum Tab : size_t { COMMANDS, NOTICE };

        UIGmTools();

        void update() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void toggle_active() override;

        // A ChatCommandResult arrived for the pending command or notice.
        void answered(const std::string& text, bool completed);

    protected:
        enum Buttons : uint16_t { BT_RUN, BT_SEND, FIRST_COMMAND = 10, FIRST_STYLE = 30 };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const ChoiceGrid& command_grid() const { return commands; }
        const ChoiceGrid& style_grid() const { return styles; }
        const SegmentedControl& audience() const { return scope; }
        const std::string& status() const { return message; }
        const std::string& usage() const { return arguments.hint.get_text(); }
        bool pending() const { return waiting; }
        bool refusal() const { return refused; }
        void type_arguments(const std::string& value) { arguments.set_text(value); }
        void type_notice(const std::string& value) { text.set_text(value); }
        Rectangle<int16_t> arguments_box() const { return arguments.box; }
        Rectangle<int16_t> notice_box() const { return text.box; }
        Rectangle<int16_t> status_area() const { return note_area; }

    private:
        // Shows the commands the owner's GM level allows, keeping a still-allowed choice.
        void sync_level();
        void choose(size_t command);
        void run();
        void announce();
        void sent(uint64_t request, const char* sending);
        void refresh();
        void release_focus();

        ChoiceGrid commands, styles;
        SegmentedControl scope;
        PanelField arguments, text;
        std::string message;
        Text note;
        Rectangle<int16_t> note_area;
        bool waiting = false, refused = false;
    };
}
#endif
