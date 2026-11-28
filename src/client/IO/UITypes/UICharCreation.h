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

#include "../Components/CharCreateLayout.h"
#include "../Components/CharCreateOptions.h"
#include "../Components/KeyboardBar.h"
#include "../Components/Textfield.h"
#include "../Components/TownBackdrop.h"

#include "../../Character/Look/CharLook.h"
#include "../../Graphics/Text.h"

#include <array>

namespace jrc
{
    // Character creation on one screen: the live preview on character select's town with the gender toggle and
    // name field under it, an appearance card on the right, and Create character. Explorers only (job 1).
    class UICharcreation : public UIElement
    {
    public:
        static constexpr Type TYPE = CHARCREATION;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UICharcreation();

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool clicked, Point<int16_t> cursorpos) override;
        // Enter creates, Escape goes back; Up and Down pick a card row, Left and Right change it.
        void send_key(int32_t keycode, bool pressed, bool escape) override;

        // The server's name check: a free name goes on to creation, a used one shows inline.
        void send_naming_result(bool used);
        // The server refused the creation request: true when one was pending here.
        bool creation_refused();

        const CharCreateOptions& get_options() const { return options; }
        const CharCreateLayout& get_layout() const { return layout; }
        const KeyboardBar& get_keyboard() const { return keyboard; }
        const std::string& get_error() const { return error; }
        size_t get_focus_row() const { return focus_row; }

    protected:
        Button::State button_pressed(uint16_t id) override;

    private:
        enum Buttons : uint16_t
        {
            BT_CREATE,
            BT_BACK,
            BT_RANDOM,
            BT_RESET,
            BT_MALE,
            BT_FEMALE,
            // Previous and next per carousel row, then one per swatch.
            BT_ARROW0 = 8,
            BT_SWATCH0 = BT_ARROW0 + 2 * CharCreateLayout::ROWS
        };

        void load();
        void layout_controls();
        // Docks the name field and Create in the keyboard bar while the on-screen keyboard is open.
        void dock();
        // Applies the options to the preview and the item names.
        void refresh_look();
        void cycle(size_t row, int step);
        void submit();
        void go_back();
        void show_error(const std::string& text);

        void draw_card() const;
        void draw_preview(float alpha) const;

        TownBackdrop town;
        CharCreateLayout layout;
        KeyboardBar keyboard;
        CharCreateOptions options;
        CharLook newchar;
        Textfield namechar;
        bool loaded = false;
        // The name sent for checking, then for creation; empty while nothing is pending.
        std::string pending_name;
        bool creating = false;
        std::string error;
        size_t focus_row = 0;
        bool keyboard_used = false;

        Text title, heading, hint, error_label;
        std::array<Text, CharCreateLayout::ROWS> labels, items;
    };
}
