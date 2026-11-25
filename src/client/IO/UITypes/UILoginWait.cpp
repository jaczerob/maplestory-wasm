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
//#pragma once
#include "UILoginWait.h"

#include "../../Constants.h"
#include "../../Graphics/Sprite.h"

#include "nlnx/nx.hpp"


namespace jrc
{
    UILoginwait::UILoginwait()
    {
        nl::node src = nl::nx::ui["Login.img"]["Notice"]["Loading"];

        background = src["backgrnd"];
        circle     = { src["circle"], { 125, 72 } };

        dimension = { 282, 144 };
        update_screen(Constants::viewwidth(), Constants::viewheight());
        active    = true;
    }

    void UILoginwait::draw(float alpha) const
    {
        background.draw({ position });
        circle.draw(position, alpha);
    }

    void UILoginwait::update()
    {
        circle.update();
    }

    void UILoginwait::update_screen(int16_t width, int16_t height)
    {
        if (width >= 800 && height >= 600 && !Constants::touch_first())
        {
            center_on_screen();
            return;
        }
        const auto& area = Constants::usable_ui();
        set_default_position({
            static_cast<int16_t>(area.l() + std::max(0, (area.width() - dimension.x()) / 2)),
            static_cast<int16_t>(area.t() + std::max(0, (area.height() - dimension.y()) / 2))
        });
    }
}
