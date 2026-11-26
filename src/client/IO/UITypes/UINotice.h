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
#pragma once
#include "../UIWindow.h"
#include "../Components/Textfield.h"

#include "../../Graphics/Text.h"

#include <functional>
#include <string>
#include <vector>

namespace jrc
{
    // Small centered modal: message, optional field row, and pill buttons. Reads no NX data.
    class UINotice : public UIWindow
    {
    public:
        static constexpr Type TYPE = NOTICE;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        void draw(float alpha) const override;
        void update_screen(int16_t width, int16_t height) override;

    protected:
        explicit UINotice(std::string message, bool field = false);

        // Adds a pill button; buttons line up right to left in the order added.
        void add_button(uint16_t id, const std::string& label);
        // Field row relative to the window; empty without a field.
        Rectangle<int16_t> field_area() const { return field_row; }

    private:
        std::string message_text;
        Text message;
        bool field;
        Rectangle<int16_t> field_row;
        std::vector<uint16_t> order;
    };


    class UIRotationNotice : public UINotice
    {
    public:
        UIRotationNotice();
    };

    class UIYesNo : public UINotice
    {
    public:
        UIYesNo(std::string question, std::function<void(bool yes)> yesnohandler);

        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons : int16_t
        {
            YES, NO
        };

        std::function<void(bool yes)> yesnohandler;
    };


    class UIOk : public UINotice
    {
    public:
        UIOk(std::string question, std::function<void()> okhandler);

        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons : int16_t
        {
            OK
        };

        std::function<void()> okhandler;
    };


    class UIEnterNumber : public UINotice
    {
    public:
        UIEnterNumber(std::string question, std::function<void(int32_t number)> numhandler,
            int32_t min, int32_t max, int32_t def);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        void handlestring(std::string numstr);

        enum Buttons : int16_t
        {
            OK, CANCEL
        };

        std::function<void(int32_t number)> numhandler;
        Textfield numfield;
        int32_t min;
        int32_t max;
    };
}
