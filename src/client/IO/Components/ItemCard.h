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
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"
#include "../../Template/Rectangle.h"

#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    // Item popup card (docs/mobile-ui/unified-ui.md#windows): a HEADER band with a large icon tile, the name and
    // the type, then a WELL box of requirement rows, a divider and the description on BODY, and an optional row at
    // the bottom for the owner's action buttons. Screen UI pixels.
    class ItemCard
    {
    public:
        // Loads the item's art and text; count above one shows on the tile, and a note (such as "Equipped") across
        // its foot. Reads ItemData and EquipData: call from update or draw only.
        void set_item(int32_t item_id, int32_t count, const std::string& caption = {});
        // Places the card; actions reserves the bottom row for buttons.
        void set_area(const Rectangle<int16_t>& bounds, bool actions);

        const Rectangle<int16_t>& bounds() const { return card; }
        // Header square at the right for a Close glyph button.
        Rectangle<int16_t> close_area() const;
        // Inset action row; empty without actions.
        Rectangle<int16_t> action_area() const;
        void draw() const;

    private:
        Rectangle<int16_t> header() const;
        Rectangle<int16_t> slot() const;

        Texture icon;
        Text count;
        Text name;
        Text type;
        Text note;
        // Requirement label and value.
        std::vector<std::pair<Text, Text>> rows;
        Text description;
        std::string full_name;
        std::string full_description;
        Rectangle<int16_t> card;
        bool actions = false;
    };
}
