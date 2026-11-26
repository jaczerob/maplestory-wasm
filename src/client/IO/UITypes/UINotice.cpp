//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UINotice.h"

#include "../UI.h"
#include "../Components/PanelShell.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double MAX_WIDTH = 320;
        constexpr double MARGIN = 8;
        constexpr double PADDING = 16;
        constexpr double GAP = 12;
        constexpr double TARGET = 44;
        constexpr double FIELD_TEXT = 24;

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    UINotice::UINotice(std::string text, bool has_field)
        : UIWindow({0, 0}), message_text(std::move(text)), field(has_field) {}

    void UINotice::add_button(uint16_t id, const std::string& label)
    {
        buttons[id] = std::make_unique<PanelButton>(PanelButton::PILL, label);
        order.push_back(id);
    }

    void UINotice::update_screen(int16_t, int16_t)
    {
        const auto& area = Constants::usable_ui();
        const int16_t pad = px(PADDING), gap = px(GAP), target = px(TARGET);
        const auto width = static_cast<int16_t>(std::max<int>(2 * pad + 1,
            std::min<int>(area.width() - 2 * px(MARGIN), px(MAX_WIDTH))));
        message = Text(Text::A12M, Text::CENTER, Text::WHITE, message_text, static_cast<uint16_t>(width - 2 * pad));

        int16_t top = pad + message.height() + gap;
        field_row = {};
        if (field)
        {
            field_row = {pad, static_cast<int16_t>(width - pad), top, static_cast<int16_t>(top + target)};
            top += target + gap;
        }
        dimension = {width, static_cast<int16_t>(top + target + pad)};
        position = {static_cast<int16_t>(area.l() + (area.width() - width) / 2),
            static_cast<int16_t>(area.t() + (area.height() - dimension.y()) / 2)};

        std::vector<PanelButton*> row;
        for (auto id : order)
            row.push_back(static_cast<PanelButton*>(buttons.at(id).get()));
        PanelButton::place_row(row, {pad, static_cast<int16_t>(width - pad), top, static_cast<int16_t>(top + target)},
            true);
    }

    void UINotice::draw(float alpha) const
    {
        UIStyle::draw_panel(get_bounds(), UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        message.draw({static_cast<int16_t>(position.x() + dimension.x() / 2), static_cast<int16_t>(position.y() + px(PADDING))});
        if (field)
            UIStyle::draw_panel({field_row.getlt() + position, field_row.getrb() + position}, UIStyle::CELL_RADIUS,
                UIStyle::CELL, UIStyle::ACCENT);
        UIElement::draw(alpha);
    }


    UIRotationNotice::UIRotationNotice() : UINotice("Rotate your device to play.")
    {
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    UIYesNo::UIYesNo(std::string q, std::function<void(bool)> yh)
        : UINotice(std::move(q)), yesnohandler(std::move(yh))
    {
        add_button(YES, "Yes");
        add_button(NO, "No");
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIYesNo::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed)
        {
            return;
        }

        if (keycode == KeyAction::RETURN)
        {
            yesnohandler(true);
            active = false;
        }
        else if (escape)
        {
            yesnohandler(false);
            active = false;
        }
    }

    Button::State UIYesNo::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case YES:
            yesnohandler(true);
            break;
        case NO:
            yesnohandler(false);
            break;
        }

        active = false;

        return Button::PRESSED;
    }


    UIOk::UIOk(std::string q, std::function<void()> oh)
        : UINotice(std::move(q)), okhandler(std::move(oh))
    {
        add_button(OK, "OK");
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIOk::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed)
        {
            return;
        }

        if (keycode == KeyAction::RETURN || escape)
        {
            okhandler();
            active = false;
        }
    }

    Button::State UIOk::button_pressed(uint16_t buttonid)
    {
        if (buttonid == OK)
        {
            okhandler();
        }

        active = false;

        return Button::PRESSED;
    }


    UIEnterNumber::UIEnterNumber(std::string q, std::function<void(int32_t)> nh, int32_t mi, int32_t ma, int32_t de)
        : UINotice(std::move(q), true), numhandler(std::move(nh)), min(mi), max(ma)
    {
        add_button(OK, "OK");
        add_button(CANCEL, "Cancel");

        numfield = Textfield(Text::A12M, Text::LEFT, Text::WHITE, {}, 9);
        update_screen(Constants::viewwidth(), Constants::viewheight());
        numfield.set_browser_input(min < 0 ? Textfield::BrowserInput::Text : Textfield::BrowserInput::Number);
        numfield.set_state(Textfield::FOCUSED);
        numfield.change_text(std::to_string(de));
        numfield.set_enter_callback([&](std::string numstr){
            handlestring(numstr);
        });
    }

    void UIEnterNumber::update_screen(int16_t width, int16_t height)
    {
        UINotice::update_screen(width, height);
        const auto row = field_area();
        const int16_t inset = px(PADDING) / 2, text = px(FIELD_TEXT);
        const auto top = static_cast<int16_t>(row.t() + (row.height() - text) / 2);
        numfield.set_bounds({static_cast<int16_t>(row.l() + inset), static_cast<int16_t>(row.r() - inset), top,
            static_cast<int16_t>(top + text)});
    }

    void UIEnterNumber::draw(float alpha) const
    {
        UINotice::draw(alpha);

        numfield.draw(position);
    }

    void UIEnterNumber::update()
    {
        UIElement::update();

        numfield.update(position);
    }

    UIElement::CursorResult UIEnterNumber::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (numfield.get_state() == Textfield::NORMAL)
        {
            // The whole field row is the touch target.
            const auto row = field_area();
            const auto inside = Rectangle<int16_t>(row.getlt() + position, row.getrb() + position).contains(cursorpos);
            const auto text = numfield.get_bounds();
            const auto target = inside ? Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) :
                cursorpos;
            Cursor::State nstate = numfield.send_cursor(target, clicked);
            if (nstate != Cursor::IDLE)
            {
                return { nstate, true };
            }
        }
        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    void UIEnterNumber::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (!pressed)
        {
            return;
        }

        if (keycode == KeyAction::RETURN)
        {
            handlestring(numfield.get_text());
        }
        else if (escape)
        {
            UI::get().remove_textfield();
            active = false;
        }
    }

    Button::State UIEnterNumber::button_pressed(uint16_t buttonid)
    {
        switch (buttonid)
        {
        case OK:
            handlestring(numfield.get_text());
            break;
        }

        UI::get().remove_textfield();
        active = false;

        return Button::PRESSED;
    }

    void UIEnterNumber::handlestring(std::string numstr)
    {
        if (numstr.size() > 0)
        {
            int32_t num;
            try
            {
                num = std::stoi(numstr);
                if (num >= min && num <= max)
                {
                    numhandler(num);
                    UI::get().remove_textfield();
                    active = false;
                }
            }
            catch (const std::exception&) {}
        }

        buttons[OK]->set_state(Button::NORMAL);
    }
}
