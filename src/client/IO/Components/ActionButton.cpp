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
#include "ActionButton.h"

#include <algorithm>

namespace jrc
{
    ActionButton::ActionButton(UIIcons::Glyph button_glyph, const std::string& label)
        : PanelButton(ROUND, label), glyph(button_glyph)
    {
    }

    void ActionButton::draw(Point<int16_t> parentpos) const
    {
        PanelButton::draw(parentpos);
        if (!active) return;
        const auto box = bounds(parentpos);
        const auto size = std::min<int16_t>(box.width(), static_cast<int16_t>(box.height() - LABEL_HEIGHT));
        const auto left = static_cast<int16_t>(box.l() + (box.width() - size) / 2);
        const Rectangle<int16_t> face(left, static_cast<int16_t>(left + size), box.t(), static_cast<int16_t>(box.t() + size));
        UIIcons::draw_glyph(glyph, face, state == DISABLED ? UIStyle::TEXT_MUTED : UIStyle::GLYPH);
    }
}
