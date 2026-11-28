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
#include "../UIElement.h"

#include "../Components/KeyboardBar.h"
#include "../Components/LoginLayout.h"
#include "../Components/MapPrefetch.h"
#include "../Components/Textfield.h"

#include "../../Graphics/Texture.h"

#include <string>

namespace jrc
{
    // Login screen: sky, art and logo around a "Log in" window with the ID and password fields,
    // Remember ID, an inline failure line and an optional "Create account" link. While the on-screen keyboard
    // is open, the focused field and Log in dock in a KeyboardBar above it.
    // Each one picks the next character select town and streams its art meanwhile.
    class UILogin : public UIElement
    {
    public:
        static constexpr Type TYPE = LOGIN;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        // Shown for server-side failures and when the server lists no channel.
        static constexpr const char* SERVER_UNAVAILABLE = "The server is unavailable. Try again later.";

        UILogin();

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        CursorResult send_cursor(bool clicked, Point<int16_t> cursor_pos) override;

        // Shows text under the fields; empty text hides the line.
        void show_error(const std::string& text);
        // The inline text for a login failure reason; empty when the reason keeps its notice.
        static std::string failure_text(int32_t reason);

    protected:
        Button::State button_pressed(uint16_t id) override;

    private:
        void login();
        void load_art();
        void layout_controls();
        // Docks the focused field (the password, else the ID) in the keyboard bar while it shows.
        void dock_fields();

        enum Buttons
        {
            BT_LOGIN,
            BT_REMEMBER,
            BT_CREATE_ACCOUNT
        };

    protected:
        Textfield account;
        Textfield password;
        Texture sky;
        Texture art;
        Texture logo;
        Text title;
        Text account_hint;
        Text password_hint;
        Text remember_label;
        Text link_label;
        Text error_label;
        LoginLayout layout;
        KeyboardBar keyboard;
        MapPrefetch town;
        std::string error_text;
        std::string website;
        bool saveid = false;
        // Whether the keyboard bar shows the password rather than the ID.
        bool password_docked = false;
        bool art_loaded = false;
    };
}
