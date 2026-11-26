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

#include "../Components/Gauge.h"
#include "../Components/MapleFrame.h"

#include "../../Character/CharStats.h"
#include "../../Character/Look/CharLook.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

namespace jrc
{
    // Portrait, name, level, HP and MP in the status rect, and the EXP bar.
    class UIPlayerStatus : public UIElement
    {
    public:
        static constexpr Type TYPE = PLAYERSTATUS;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        explicit UIPlayerStatus(const CharStats& stats, const CharLook* look = nullptr);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        UIElement::Type get_type() const override;

        // Status panel bounds; empty when the layout has no room for it.
        Rectangle<int16_t> panel_bounds() const;

    private:
        void update_layout();
        void update_labels();
        float exp_percent() const;
        float hp_percent() const;
        float mp_percent() const;

        const CharStats& stats;
        const CharLook* look;
        Rectangle<int16_t> panel;
        Rectangle<int16_t> exp_area;
        MapleFrame frame;
        Point<int16_t> frame_size;
        Point<int16_t> frame_anchor;
        Texture background;
        Texture gauge_background;
        Gauge expbar;
        Gauge hpbar;
        Gauge mpbar;
        Text exptext;
        Text hptext;
        Text mptext;
        Text leveltext;
        Text namelabel;
    };
}
