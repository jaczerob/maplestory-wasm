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
#include "UIBuffList.h"

#include "../UI.h"
#include "../Components/UIHudLayout.h"
#include "UIMiniMap.h"
#include "UIQuestTracker.h"
#include "UIStatusBar.h"
#include "../HudStyle.h"

#include "../../Data/ItemData.h"
#include "../../Data/SkillData.h"

#include "nlnx/node.hpp"

#include <algorithm>
#include <vector>

namespace jrc
{
    BuffIcon::BuffIcon(int32_t buff, int32_t dur)
        : cover(IconCover::BUFF, dur - FLASH_TIME) {

        buffid = buff;
        duration = dur;
        opacity.set(1.0f);
        opcstep = -0.05f;

        if (buffid >= 0)
        {
            nl::node src = SkillData::source(buffid);
            icon = src["icon"];
        }
        else
        {
            icon = ItemData::get(-buffid)
                .get_icon(true);
        }
    }

    void BuffIcon::draw(Point<int16_t> position, float alpha) const
    {
        icon.draw({position + icon.get_origin(), opacity.get(alpha)});
        cover.draw(position + Point<int16_t>(1, 1), alpha);
    }

    bool BuffIcon::update()
    {
        if (duration <= FLASH_TIME)
        {
            opacity += opcstep;

            bool fadedout = opcstep < 0.0f && opacity.last() <= 0.0f;
            bool fadedin = opcstep > 0.0f && opacity.last() >= 1.0f;
            if (fadedout || fadedin)
                opcstep = -opcstep;
        }

        cover.update();

        duration -= Constants::TIMESTEP;
        return duration < Constants::TIMESTEP;
    }


    UIBuffList::UIBuffList()
    {
        update_screen(Constants::viewwidth(), Constants::viewheight());
        active = true;
    }

    void UIBuffList::draw(float alpha) const
    {
        std::vector<Rectangle<int16_t>> reserved;
        if (Constants::touch_first())
        {
            const auto layout = TouchHudLayout::current();
            reserved = {layout.player, layout.quest, layout.map, layout.menu, layout.notifications,
                layout.movement, layout.chat, layout.attack, layout.jump, layout.talk, layout.loot,
                layout.potion, layout.page, layout.exp};
            reserved.insert(reserved.end(), layout.quickslots.begin(), layout.quickslots.end());
        }
        else if (hud_style() == HudStyle::MODERN)
            if (auto status = UI::get().get_element<UIStatusbar>()) reserved.push_back(status->player_panel_bounds());
        if (auto tracker = UI::get().get_element<UIQuestTracker>(); tracker && tracker->is_active())
            reserved.push_back(tracker->get_bounds());
        if (auto minimap = UI::get().get_element<UIMiniMap>(); minimap && minimap->is_active())
            reserved.push_back(minimap->get_bounds());

        const auto usable = Constants::usable_ui();
        const auto right = usable.r() - 50;
        const auto top = usable.t() + 40;
        const int32_t columns = std::max(0, (usable.width() - 50) / 36 + 1);
        const int32_t rows = std::max(0, (usable.b() - top - 32) / 36 + 1);
        size_t slot = 0;
        for (auto& icon : icons)
        {
            while (slot < static_cast<size_t>(columns * rows))
            {
                int32_t x = right - static_cast<int32_t>(slot % columns) * 36;
                int32_t y = top + static_cast<int32_t>(slot / columns) * 36;
                ++slot;
                Rectangle<int16_t> bounds(
                    static_cast<int16_t>(x), static_cast<int16_t>(x + 32),
                    static_cast<int16_t>(y), static_cast<int16_t>(y + 32));
                if (usable.contains(bounds.getlt()) && usable.contains(bounds.getrb()) &&
                    std::none_of(reserved.begin(), reserved.end(), [&bounds](const auto& area) {
                        return !area.empty() && bounds.overlaps(area);
                }))
                {
                    icon.second.draw(bounds.getlt(), alpha);
                    break;
                }
            }
        }
    }

    void UIBuffList::update()
    {
        for (auto iter = icons.begin(); iter != icons.end();)
        {
            bool expired = iter->second.update();
            if (expired)
            {
                iter = icons.erase(iter);
            }
            else
            {
                iter++;
            }
        }
    }

    void UIBuffList::update_screen(int16_t, int16_t)
    {
        const auto usable = Constants::usable_ui();
        position = {
            static_cast<int16_t>(std::max<int>(usable.l(), usable.r() - 50)),
            static_cast<int16_t>(usable.t() + 40)
        };
        dimension = { 32, 32 };
    }

    UIElement::CursorResult UIBuffList::send_cursor(bool pressed, Point<int16_t> cursorposition)
    {
        return UIElement::send_cursor(pressed, cursorposition);
    }

    bool UIBuffList::is_in_range(Point<int16_t> cursorposition) const
    {
        return !Constants::touch_first() && UIElement::is_in_range(cursorposition);
    }

    void UIBuffList::add_buff(int32_t buffid, int32_t duration)
    {
        icons.emplace(
            std::piecewise_construct,
            std::forward_as_tuple(buffid),
            std::forward_as_tuple(buffid, duration)
        );
    }
}
