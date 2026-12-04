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
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"
#include "UIMiniMap.h"
#include "UIQuestTracker.h"

#include "../../Data/ItemData.h"
#include "../../Data/SkillData.h"
#include "../../Net/FieldActions.h"

#include "nlnx/node.hpp"

#include <algorithm>
#include <vector>

namespace jrc
{
    BuffIcon::BuffIcon(int32_t buff, int32_t dur) : buffid(buff), total(dur), duration(dur), opcstep(-0.05f)
    {
        opacity.set(1.0f);
    }

    void BuffIcon::draw(const Rectangle<int16_t>& bounds, float alpha) const
    {
        icon.draw(DrawArgument(bounds.getlt() + icon.get_origin(), bounds.getlt() + icon.get_origin(),
            bounds.getrb() - bounds.getlt(), 1.0f, 1.0f, opacity.get(alpha), 0.0f));
        // The elapsed share shades the icon from the bottom, full by the final blinking seconds.
        const float elapsed = gauge >= 0.0f ? gauge : total > FLASH_TIME ?
            std::clamp(1.0f - static_cast<float>(duration - FLASH_TIME) / (total - FLASH_TIME), 0.0f, 1.0f) : 1.0f;
        const auto shade = static_cast<int16_t>(bounds.height() * elapsed);
        if (shade > 0)
            UIStyle::draw_rounded({bounds.l(), bounds.r(), static_cast<int16_t>(bounds.b() - shade), bounds.b()}, 0,
                UIStyle::TRACK);
    }

    bool BuffIcon::update()
    {
        if (!loaded)
        {
            loaded = true;
            icon = buffid >= 0 ? Texture(SkillData::source(buffid)["icon"]) : ItemData::get(-buffid).get_icon(true);
        }
        if (duration <= FLASH_TIME)
        {
            opacity += opcstep;

            bool fadedout = opcstep < 0.0f && opacity.last() <= 0.0f;
            bool fadedin = opcstep > 0.0f && opacity.last() >= 1.0f;
            if (fadedout || fadedin)
                opcstep = -opcstep;
        }

        duration -= Constants::TIMESTEP;
        return duration < Constants::TIMESTEP;
    }


    UIBuffList::UIBuffList()
    {
        active = true;
    }

    void UIBuffList::draw(float alpha) const
    {
        for (const auto& [buff, bounds] : placed()) icons.at(buff).draw(bounds, alpha);
    }

    std::vector<std::pair<int32_t, Rectangle<int16_t>>> UIBuffList::placed() const
    {
        // Fill rows from the buff row beneath the status panel, skipping other HUD rectangles.
        const auto layout = UnifiedHudLayout::current();
        std::vector<Rectangle<int16_t>> reserved{layout.status, layout.quest, layout.band, layout.map_row,
            layout.party_button, layout.chat, layout.exp, layout.exp_label, layout.notifications, layout.joystick,
            layout.attack, layout.jump, layout.talk, layout.page_button, layout.page_dots, layout.autobattle,
            layout.action_prev, layout.action_next};
        reserved.insert(reserved.end(), layout.icon_buttons.begin(), layout.icon_buttons.end());
        reserved.insert(reserved.end(), layout.skills.begin(), layout.skills.begin() + layout.skill_count);
        reserved.insert(reserved.end(), layout.items.begin(), layout.items.begin() + layout.item_count);
        reserved.insert(reserved.end(), layout.action_cells.begin(), layout.action_cells.end());
        if (auto tracker = UI::get().get_element<UIQuestTracker>(); tracker && tracker->is_active())
            reserved.push_back(tracker->get_bounds());
        if (auto minimap = UI::get().get_element<UIMiniMap>(); minimap && minimap->is_active())
            reserved.push_back(minimap->get_bounds());

        const auto usable = Constants::usable_ui();
        const auto left = layout.buffs.l();
        const auto top = layout.buffs.t();
        const int32_t size = layout.buffs.height(), step = size + Constants::hud_pixels(4);
        std::vector<std::pair<int32_t, Rectangle<int16_t>>> shown;
        if (size <= 0) return shown;
        const int32_t columns = std::max(0, (usable.r() - left - size) / step + 1);
        const int32_t rows = std::max(0, (usable.b() - top - size) / step + 1);
        size_t slot = 0;
        for (auto& icon : icons)
        {
            while (slot < static_cast<size_t>(columns * rows))
            {
                int32_t x = left + static_cast<int32_t>(slot % columns) * step;
                int32_t y = top + static_cast<int32_t>(slot / columns) * step;
                ++slot;
                Rectangle<int16_t> bounds(
                    static_cast<int16_t>(x), static_cast<int16_t>(x + size),
                    static_cast<int16_t>(y), static_cast<int16_t>(y + size));
                if (usable.contains(bounds.getlt()) && usable.contains(bounds.getrb()) &&
                    std::none_of(reserved.begin(), reserved.end(), [&bounds](const auto& area) {
                        return !area.empty() && bounds.overlaps(area);
                }))
                {
                    shown.emplace_back(icon.first, bounds);
                    break;
                }
            }
        }
        return shown;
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

    UIElement::CursorResult UIBuffList::send_cursor(bool, Point<int16_t> cursorposition)
    {
        // CANGRAB lets a touch long press reach rightclick.
        return buff_at(cursorposition) ? CursorResult(Cursor::CANGRAB, true) : CursorResult();
    }

    bool UIBuffList::is_in_range(Point<int16_t> cursorposition) const
    {
        // Only icons capture input, so clicks and taps elsewhere reach the world.
        return buff_at(cursorposition) != 0;
    }

    void UIBuffList::rightclick(Point<int16_t> cursorposition)
    {
        if (const int32_t buff = buff_at(cursorposition)) field_actions::cancel_buff(buff);
    }

    int32_t UIBuffList::buff_at(Point<int16_t> position) const
    {
        for (const auto& [buff, bounds] : placed())
            if (bounds.contains(position)) return buff;
        return 0;
    }

    void UIBuffList::remove_buff(int32_t buffid)
    {
        icons.erase(buffid);
    }

    void UIBuffList::set_gauge(int32_t buffid, float spent)
    {
        if (const auto icon = icons.find(buffid); icon != icons.end()) icon->second.set_gauge(spent);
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
