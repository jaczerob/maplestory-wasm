#pragma once
#ifdef KITTY_TYPED_GAME
#include "UINotice.h"

#include "../Components/ChoiceGrid.h"

#include <string>

namespace jrc
{
    // Report dialog (DialogFrame) for a named character: a reason grid, an optional description, a status line,
    // Cancel and Report. It stays open for the result: acceptance closes it, a refusal shows in red.
    class UIReport : public UINotice
    {
    public:
        static constexpr Type TYPE = UIElement::REPORT;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        explicit UIReport(std::string name);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

        // A ReportResult arrived for the pending report.
        void answered(const std::string& text, bool accepted);
        const std::string& target() const { return name; }

    protected:
        enum Buttons : uint16_t { SEND, CANCEL, FIRST_REASON };

        Button::State button_pressed(uint16_t id) override;
        void dismiss() override;

        const ChoiceGrid& reasons() const { return reason; }
        const std::string& status() const { return message; }
        bool pending() const { return waiting; }
        bool refusal() const { return refused; }
        void type_description(const std::string& text) { description.set_text(text); }
        Rectangle<int16_t> description_box() const { return description.box; }
        Rectangle<int16_t> status_area() const { return note_area; }

    private:
        void submit();
        void close();
        void refresh();

        std::string name;
        ChoiceGrid reason;
        PanelField description;
        std::string message;
        Text note;
        Rectangle<int16_t> note_area;
        bool waiting = false, refused = false;
    };
}
#endif
