#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Data/ItemData.h"

#include <charconv>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double PADDING = 16;
        constexpr double GAP = 12;
        constexpr double ITEM_ROW = 52;
        constexpr double STEPPER_WIDTH = 360;
        constexpr double FIELD_INSET = 8;
        constexpr double FIELD_TEXT = 24;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        double ui_per_css() { return Constants::ui_per_css(); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Stepper face height: a button's 36 CSS px, 44 on touch.
        double stepper_row() { return Constants::touch_first() ? 44 : 36; }
    }

    UINotice::UINotice(std::string title_text, std::string text, bool closable)
        : UIWindow({0, 0}), title(Text::A13B, Text::LEFT, Text::WHITE, title_text), message_text(std::move(text))
    {
        if (!closable) return;
        buttons[CLOSE] = std::make_unique<PanelButton>(PanelButton::GLYPH);
        static_cast<PanelButton&>(*buttons[CLOSE]).set_glyph(UIIcons::Glyph::CLOSE);
    }

    void UINotice::set_buttons(uint16_t primary_id, const std::string& primary_label, int secondary_id,
        const std::string& secondary_label)
    {
        primary = primary_id;
        buttons[primary_id] = std::make_unique<PanelButton>(PanelButton::BUTTON, primary_label);
        secondary = secondary_id;
        if (secondary >= 0)
            buttons[static_cast<uint16_t>(secondary)] = std::make_unique<PanelButton>(PanelButton::BUTTON,
                secondary_label, PanelButton::SECONDARY);
    }

    void UINotice::update_screen(int16_t, int16_t)
    {
        const auto& usable = Constants::usable_ui();
        const bool touch = Constants::touch_first();
        const int16_t pad = px(PADDING), gap = px(GAP);
        const int width = DialogFrame::compute(usable, ui_per_css(), 0, touch).card.width();
        message = Text(Text::A12M, Text::CENTER, Text::WHITE, message_text,
            static_cast<uint16_t>(std::max(1, width - 2 * pad)));
        const int16_t extra = content_height > 0 ? px(content_height) : 0;
        const int body = 2 * pad + (message_text.empty() ? 0 : message.height()) + (extra > 0 ? gap + extra : 0);
        layout = DialogFrame::compute(usable, ui_per_css(), static_cast<int16_t>(body), touch);
        position = layout.card.getlt();
        dimension = layout.card.getrb() - layout.card.getlt();

        const int content_top = layout.body.b() - pad - extra;
        content_area = extra > 0 ? make_rect(layout.body.l() + pad, layout.body.r() - pad, content_top, content_top + extra) :
            Rect();
        if (buttons.count(CLOSE))
            static_cast<PanelButton&>(*buttons[CLOSE]).set_area({layout.close.getlt() - position,
                layout.close.getrb() - position});
        if (primary >= 0)
            layout.place_buttons(static_cast<PanelButton&>(*buttons.at(static_cast<uint16_t>(primary))),
                secondary >= 0 ? static_cast<PanelButton*>(buttons.at(static_cast<uint16_t>(secondary)).get()) : nullptr,
                position);
    }

    void UINotice::draw(float alpha) const
    {
        layout.draw(Constants::screen_ui(), title);
        if (!message_text.empty())
            message.draw(DrawArgument(Point<int16_t>(layout.body.get_horizontal().center(),
                static_cast<int16_t>(layout.body.t() + px(PADDING))), UIStyle::TEXT));
        UIElement::draw(alpha);
    }

    Button::State UINotice::button_pressed(uint16_t buttonid)
    {
        if (buttonid == CLOSE)
        {
            active = false;
            dismiss();
        }
        return Button::PRESSED;
    }


    UIRotationNotice::UIRotationNotice() : UINotice("Rotate Device", "Rotate your device to play.", false)
    {
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    UIYesNo::UIYesNo(std::string q, std::function<void(bool)> yh, const std::string& yes, const std::string& no,
        std::string title)
        : UINotice(std::move(title), std::move(q)), yesnohandler(std::move(yh))
    {
        set_buttons(YES, yes, NO, no);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIYesNo::answer(bool yes)
    {
        active = false;
        yesnohandler(yes);
    }

    void UIYesNo::dismiss()
    {
        answer(false);
    }

    void UIYesNo::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed || !active) return;
        if (keycode == KeyAction::RETURN) answer(true);
        else if (escape) answer(false);
    }

    Button::State UIYesNo::button_pressed(uint16_t buttonid)
    {
        if (buttonid == YES || buttonid == NO) answer(buttonid == YES);
        else return UINotice::button_pressed(buttonid);
        return Button::PRESSED;
    }


    UIOk::UIOk(std::string q, std::function<void()> oh, std::string title)
        : UINotice(std::move(title), std::move(q)), okhandler(std::move(oh))
    {
        set_buttons(OK, "OK");
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIOk::dismiss()
    {
        active = false;
        okhandler();
    }

    void UIOk::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && active && (keycode == KeyAction::RETURN || escape)) dismiss();
    }

    Button::State UIOk::button_pressed(uint16_t buttonid)
    {
        if (buttonid == OK) dismiss();
        else return UINotice::button_pressed(buttonid);
        return Button::PRESSED;
    }


    UIEnterNumber::UIEnterNumber(std::string q, std::function<void(int32_t)> nh, int32_t mi, int32_t ma, int32_t de,
        int32_t item, const std::string& action)
        : UINotice("Quantity", std::move(q)), numhandler(std::move(nh)), min(mi), max(ma), item_id(item),
          item_name(Text::A12B, Text::LEFT, Text::WHITE), item_count(Text::A11B, Text::LEFT, Text::WHITE)
    {
        set_buttons(OK, action, CANCEL, "Cancel");
        set_content_height(static_cast<int16_t>((item_id > 0 ? ITEM_ROW + GAP : 0) + stepper_row()));
        quantity.set_range(min, max);
        quantity.set_value(de);

        numfield = Textfield(Text::A12B, Text::LEFT, Text::SLATE, {}, 10);
        update_screen(Constants::viewwidth(), Constants::viewheight());
        numfield.set_browser_input(min < 0 ? Textfield::BrowserInput::Text : Textfield::BrowserInput::Number);
        numfield.set_state(Textfield::FOCUSED);
        numfield.change_text(std::to_string(quantity.value()));
        numfield.set_enter_callback([this](std::string numstr) { handlestring(numstr); });
    }

    void UIEnterNumber::update_screen(int16_t width, int16_t height)
    {
        UINotice::update_screen(width, height);
        const auto area = content();
        const int16_t row = px(stepper_row());
        item_area = item_id > 0 ? make_rect(area.l(), area.r(), area.t(), area.t() + px(ITEM_ROW)) : Rect();
        const int stepper_width = std::min<int>(area.width(), px(STEPPER_WIDTH));
        const int left = area.l() + (area.width() - stepper_width) / 2;
        quantity.set_area(make_rect(left, left + stepper_width, area.b() - row, area.b()));

        const auto field = quantity.value_bounds();
        const int16_t inset = px(FIELD_INSET), text = px(FIELD_TEXT);
        const int top = field.t() + (field.height() - text) / 2;
        numfield.set_bounds(make_rect(field.l() + inset - position.x(), field.r() - inset - position.x(),
            top - position.y(), top + text - position.y()));
    }

    void UIEnterNumber::update()
    {
        UIElement::update();
        if (!item_loaded && item_id > 0)
        {
            // ItemData reads NX data, so the item loads here rather than in the constructor.
            item_loaded = true;
            const auto& data = ItemData::get(item_id);
            item_icon = data.get_icon(false);
            item_name.change_text(data.get_name());
            fit_text(item_name, static_cast<int16_t>(item_area.width() - px(ITEM_ROW) - px(GAP)));
        }
        numfield.update(position);
    }

    void UIEnterNumber::draw(float alpha) const
    {
        UINotice::draw(alpha);
        if (item_id > 0)
        {
            // The slot and the name, centred together.
            const int slot = px(ITEM_ROW), gap = px(GAP);
            const int left = item_area.l() + (item_area.width() - slot - gap - item_name.width()) / 2;
            draw_slot(make_rect(left, left + slot, item_area.t(), item_area.b()), item_icon, item_count, false);
            draw_text_in(item_name, make_rect(left + slot + gap, item_area.r(), item_area.t(), item_area.b()), Text::LEFT,
                UIStyle::TEXT);
        }
        quantity.draw();
        // The typed field replaces the stepper's own value label.
        UIStyle::draw_rounded(quantity.value_bounds(), UIStyle::SLOT_RADIUS, UIStyle::CARD);
        numfield.draw(position);
    }

    bool UIEnterNumber::sync_typed()
    {
        const std::string& typed = numfield.get_text();
        int32_t value = 0;
        const auto [end, error] = std::from_chars(typed.data(), typed.data() + typed.size(), value);
        if (error != std::errc() || end != typed.data() + typed.size()) return false;
        quantity.set_value(value);
        return true;
    }

    UIElement::CursorResult UIEnterNumber::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        for (int control = 0; control < Stepper::NUM_CONTROLS; ++control)
        {
            if (!quantity.control_bounds(static_cast<Stepper::Control>(control)).contains(cursorpos)) continue;
            const uint64_t press = UI::get().get_cursor_press_id();
            if (clicked && press != stepper_press)
            {
                stepper_press = press;
                sync_typed();
                quantity.press(static_cast<Stepper::Control>(control));
                numfield.change_text(std::to_string(quantity.value()));
            }
            return {clicked ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        if (numfield.get_state() == Textfield::NORMAL)
        {
            // The whole value field is the touch target.
            const auto text = numfield.get_bounds();
            const auto target = quantity.value_bounds().contains(cursorpos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
            if (const Cursor::State state = numfield.send_cursor(target, clicked); state != Cursor::IDLE)
                return {state, true};
        }
        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    void UIEnterNumber::cancel()
    {
        UI::get().remove_textfield();
        active = false;
    }

    void UIEnterNumber::dismiss()
    {
        cancel();
    }

    void UIEnterNumber::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed) return;
        if (keycode == KeyAction::RETURN) handlestring(numfield.get_text());
        else if (escape) cancel();
    }

    Button::State UIEnterNumber::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case OK:
            handlestring(numfield.get_text());
            return Button::NORMAL;
        case CANCEL:
            cancel();
            return Button::PRESSED;
        default:
            return UINotice::button_pressed(buttonid);
        }
    }

    void UIEnterNumber::handlestring(std::string numstr)
    {
        int32_t num = 0;
        const auto [end, error] = std::from_chars(numstr.data(), numstr.data() + numstr.size(), num);
        if (!numstr.empty() && error == std::errc() && end == numstr.data() + numstr.size() && num >= min && num <= max)
        {
            numhandler(num);
            cancel();
        }
        buttons[OK]->set_state(Button::NORMAL);
    }


    UIEnterText::UIEnterText(std::string title, std::string question, std::function<void(const std::string&)> th,
        size_t limit, const std::string& action, Entry kind)
        : UIEnterText(std::move(title), std::move(question),
            [th = std::move(th)](const std::string& text, const std::string&) { th(text); }, limit, Secret{}, action)
    {
        if (kind != Entry::PASSWORD) return;
        entry.set_browser_input(Textfield::BrowserInput::Password);
        entry.set_cryptchar('*');
    }

    UIEnterText::UIEnterText(std::string title, std::string question,
        std::function<void(const std::string&, const std::string&)> th, size_t limit, Secret hidden,
        const std::string& action)
        : UIEnterText(std::move(title), std::move(question),
            [th = std::move(th)](const std::string& text, const std::string& secret, size_t) { th(text, secret); },
            limit, std::move(hidden), {}, action) {}

    UIEnterText::UIEnterText(std::string title, std::string question,
        std::function<void(const std::string&, const std::string&, size_t)> th, size_t limit, Secret hidden,
        const std::vector<std::string>& choices, const std::string& action)
        : UINotice(std::move(title), std::move(question)), texthandler(std::move(th)),
          entry(Text::A12M, Text::LEFT, Text::SLATE, {}, limit)
    {
        set_buttons(OK, action, CANCEL, "Cancel");
        if (hidden.limit)
        {
            secret.emplace(hidden.limit, hidden.hint);
            secret->input.set_browser_input(Textfield::BrowserInput::Password);
            secret->input.set_cryptchar('*');
            secret->input.set_enter_callback([this](std::string) { submit(); });
        }
        if (!choices.empty()) choice.emplace(choices);
        const int rows = 1 + secret.has_value() + choice.has_value();
        set_content_height(static_cast<int16_t>(rows * stepper_row() + (rows - 1) * GAP));
        update_screen(Constants::viewwidth(), Constants::viewheight());
        entry.set_browser_input(Textfield::BrowserInput::Text);
        entry.set_state(Textfield::FOCUSED);
        entry.set_enter_callback([this](std::string) { submit(); });
    }

    void UIEnterText::update_screen(int16_t width, int16_t height)
    {
        UINotice::update_screen(width, height);
        const auto area = content();
        const int row = px(stepper_row());
        box = make_rect(area.l(), area.r(), area.t(), area.t() + row);
        const int top = box.t() + (box.height() - px(FIELD_TEXT)) / 2;
        entry.set_bounds(make_rect(box.l() + px(FIELD_INSET) - position.x(), box.r() - px(FIELD_INSET) - position.x(),
            top - position.y(), top + px(FIELD_TEXT) - position.y()));
        entry.update(position);
        int below = box.b();
        if (secret)
        {
            secret->place(make_rect(area.l(), area.r(), below + px(GAP), below + px(GAP) + row), position);
            below += px(GAP) + row;
        }
        if (choice) choice->set_area(make_rect(area.l(), area.r(), below + px(GAP), below + px(GAP) + row));
    }

    void UIEnterText::update()
    {
        UIElement::update();
        entry.update(position);
        if (secret) secret->update(position);
    }

    void UIEnterText::draw(float alpha) const
    {
        UINotice::draw(alpha);
        UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
        if (entry.get_state() == Textfield::FOCUSED) UIStyle::draw_outline(box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
        entry.draw(position);
        if (secret) secret->draw(position);
        if (choice) choice->draw();
    }

    UIElement::CursorResult UIEnterText::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        // The whole box is the touch target; the field's own bounds are one text line.
        const auto text = entry.get_bounds();
        const auto target = box.contains(cursorpos) ?
            Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
        if (const Cursor::State state = entry.send_cursor(target, clicked); state != Cursor::IDLE) return {state, true};
        if (secret)
            if (const Cursor::State state = secret->cursor(clicked, cursorpos); state != Cursor::IDLE) return {state, true};
        if (const int segment = choice ? choice->segment_at(cursorpos) : -1; segment >= 0)
        {
            if (clicked) choice->select(static_cast<size_t>(segment));
            return {clicked ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    void UIEnterText::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed) return;
        if (keycode == KeyAction::RETURN) submit();
        else if (escape) cancel();
    }

    Button::State UIEnterText::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case OK:
            submit();
            return Button::NORMAL;
        case CANCEL:
            cancel();
            return Button::PRESSED;
        default:
            return UINotice::button_pressed(buttonid);
        }
    }

    void UIEnterText::dismiss()
    {
        cancel();
    }

    void UIEnterText::submit()
    {
        if (!active || entry.get_text().empty()) return;
        const std::string text = entry.get_text(), hidden = secret ? secret->text() : std::string();
        const size_t chosen = choice ? choice->selected() : 0;
        cancel();
        texthandler(text, hidden, chosen);
    }

    void UIEnterText::cancel()
    {
        UI::get().remove_textfield();
        active = false;
    }
}
