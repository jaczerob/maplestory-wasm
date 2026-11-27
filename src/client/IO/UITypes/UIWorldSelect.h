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

#include "../../Net/Login.h"
#ifdef KITTY_TYPED_GAME
#include "../../Graphics/Text.h"
#endif

namespace jrc
{
    class UIWorldSelect : public UIElement
    {
    public:
        static constexpr Type TYPE = WORLDSELECT;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        UIWorldSelect(std::vector<World> worlds, uint8_t worldcount);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;

        uint8_t get_world_id() const;
        uint8_t get_channel_id() const;

    protected:
        Button::State button_pressed(uint16_t buttonid) override;

    private:
        enum Buttons
        {
            BT_ENTERWORLD = 0,
            BT_WORLD0 = 1,
            BT_CHANNEL0 = 17
        };

#ifdef KITTY_TYPED_GAME
        std::vector<World> offered_worlds;
        Text world_name;
#endif
        void configure_channels(const World& world);
        uint8_t worldid;
        uint8_t channelid;
        uint8_t channelcount = 0;
        Sprite backdrop;
        Sprite world_panel;
        Sprite frame;
        Sprite channel_panel;
        Sprite channel_title;
        Point<int16_t> world_shift;
        Point<int16_t> channel_shift;
    };
}

