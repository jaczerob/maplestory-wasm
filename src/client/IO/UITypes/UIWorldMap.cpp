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
#include "UIWorldMap.h"

#include "../UI.h"
#include "../Components/ActionButton.h"
#include "../Components/AreaButton.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        // The region art is drawn around this offset below the middle of the frame art.
        constexpr int16_t BASE_OFFSET = 15;
        constexpr double BACK_WIDTH = 48;
    }

    UIWorldMap::UIWorldMap() : UIPanel("World Map")
    {
        buttons[BT_BACK] = std::make_unique<ActionButton>(UIIcons::Glyph::CHEVRON_LEFT, "Back");
        buttons[BT_BACK]->set_active(false);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIWorldMap::load_art()
    {
        const nl::node helper = nl::nx::map["MapHelper.img"]["worldMap"];
        // The frame art only gives the size of the region's coordinate space.
        frame = Texture(nl::nx::ui["UIWindow2.img"]["WorldMap"]["Border"]["0"]);
        logical_size = frame.get_dimensions();
        base_position = Point<int16_t>(logical_size.x() / 2, logical_size.y() / 2 + BASE_OFFSET);
        cur_pos = helper["curPos"];
        for (size_t i = 0; i < MAPSPOT_TYPE_MAX; ++i)
            npc_pos[i] = helper["npcPos" + std::to_string(i)];
        loaded = true;
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIWorldMap::update()
    {
        UIPanel::update();
        if (!loaded) return;

        const int32_t current_mapid = Stage::get().get_mapid();
        if (current_mapid != mapid || reset_region)
        {
            mapid = current_mapid;
            reset_region = false;
            user_map = "WorldMap0" + std::to_string(mapid / 10000000);
            update_world(user_map);
        }

        for (auto& animation : npc_pos)
            animation.update();
        cur_pos.update();
    }

    void UIWorldMap::release()
    {
        UI::get().clear_tooltip(Tooltip::WORLDMAP);
        show_path_img = false;
        reset_region = true;
    }

    void UIWorldMap::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release();
    }

    void UIWorldMap::close()
    {
        release();
        UIPanel::close();
    }

    void UIWorldMap::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && escape && active && !at_root())
            update_world(parent_map);
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    Point<int16_t> UIWorldMap::scaled(Point<int16_t> point) const
    {
        return Point<int16_t>(std::lround(point.x() * scale), std::lround(point.y() * scale));
    }

    DrawArgument UIWorldMap::map_draw(Point<int16_t> point) const
    {
        return {origin + scaled(point), scale, scale};
    }

    Rectangle<int16_t> UIWorldMap::map_rect() const
    {
        return {origin, origin + scaled(logical_size)};
    }

    Point<int16_t> UIWorldMap::marker_center(size_t index) const
    {
        return origin + scaled(map_spots.at(index).first + base_position);
    }

    const UIWorldMap::MapSpot* UIWorldMap::current_spot() const
    {
        for (const auto& spot : map_spots)
            if (std::find(spot.second.map_ids.begin(), spot.second.map_ids.end(), mapid) != spot.second.map_ids.end())
                return &spot.second;
        return nullptr;
    }

    void UIWorldMap::layout_content()
    {
        const auto area = content();
        scale = std::min(area.width() / static_cast<float>(std::max<int16_t>(1, logical_size.x())),
            area.height() / static_cast<float>(std::max<int16_t>(1, logical_size.y())));
        const auto size = scaled(logical_size);
        origin = Point<int16_t>(area.l() + (area.width() - size.x()) / 2, area.t() + (area.height() - size.y()) / 2);

        const int16_t back_width = Constants::ui_pixels(BACK_WIDTH);
        const Rectangle<int16_t> back(area.l(), area.l() + back_width, area.t(),
            area.t() + Constants::ui_pixels(44) + PanelButton::LABEL_HEIGHT);
        static_cast<PanelButton&>(*buttons.at(BT_BACK)).set_area({back.getlt() - position, back.getrb() - position});
        buttons.at(BT_BACK)->set_active(!at_root());

        for (const auto& [id, image] : link_images)
        {
            const auto start = base_position - image.get_origin();
            const auto scaled_start = scaled(start);
            auto& link = buttons[id];
            if (!link) link = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
            static_cast<AreaButton*>(link.get())->set_size(scaled(start + image.get_dimensions()) - scaled_start);
            link->set_position(origin - position + scaled_start);
            link->set_active(true);
            link->set_state(Button::NORMAL);
        }
    }

    void UIWorldMap::draw_content(float alpha) const
    {
        UIStyle::draw_panel(content(), UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::BAR_BORDER);
        base_img.draw(map_draw(base_position));

        for (const auto& [id, button] : buttons)
        {
            if (id < BT_LINK0 || !button || button->get_state() != Button::MOUSEOVER) continue;
            if (auto image = link_images.find(id); image != link_images.end())
            {
                image->second.draw(map_draw(base_position));
                break;
            }
        }
        if (show_path_img)
            path_img.draw(map_draw(base_position));

        const auto* current = current_spot();
        for (const auto& spot : map_spots)
        {
            const auto marker = map_draw(base_position + spot.first);
            spot.second.marker.draw(marker);
            if (&spot.second != current) continue;
            if (spot.second.type < MAPSPOT_TYPE_MAX)
                npc_pos[spot.second.type].draw(marker, alpha);
            cur_pos.draw(marker, alpha);
        }
    }

    UIElement::CursorResult UIWorldMap::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        show_path_img = false;
        const MapSpot* nearest = nullptr;
        int64_t nearest_distance = 0;
        for (const auto& spot : map_spots)
        {
            const auto center = origin + scaled(spot.first + base_position);
            const auto marker_lt = center - scaled({10, 10});
            const auto marker_rb = marker_lt + scaled(spot.second.marker.get_dimensions());
            const auto radius = Constants::ui_pixels(15);
            const int64_t dx = cursorpos.x() - center.x(), dy = cursorpos.y() - center.y();
            const int64_t distance = dx * dx + dy * dy;
            const bool hit = Constants::touch_first() ? distance <= radius * radius :
                Rectangle<int16_t>(marker_lt, marker_rb).contains(cursorpos);
            if (!hit || (nearest && distance >= nearest_distance)) continue;
            nearest = &spot.second;
            nearest_distance = distance;
        }
        if (nearest && (!down || Constants::touch_first()))
        {
            path_img = nearest->path;
            show_path_img = path_img.is_valid();
            UI::get().show_map(Tooltip::WORLDMAP, nearest->title, nearest->description,
                nearest->map_ids.empty() ? 0 : nearest->map_ids.front(), nearest->bolded, false);
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIWorldMap::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!is_in_range(cursorpos))
        {
            UI::get().clear_tooltip(Tooltip::WORLDMAP);
            show_path_img = false;
        }
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIWorldMap::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        if (id >= BT_LINK0)
        {
            if (auto link = link_maps.find(id); link != link_maps.end())
                update_world(link->second);
            return Button::IDENTITY;
        }
        if (id == BT_BACK && !at_root())
            update_world(parent_map);
        return Button::NORMAL;
    }

    void UIWorldMap::update_world(const std::string& map)
    {
        nl::node world_map = nl::nx::map["WorldMap"][map + ".img"];
        if (!world_map)
            world_map = nl::nx::map["WorldMap"]["WorldMap.img"];

        base_img = world_map["BaseImg"][0];
        parent_map = world_map["info"]["parentMap"].get_string();

        link_images.clear();
        link_maps.clear();
        for (auto& [id, button] : buttons)
            if (id >= BT_LINK0 && button)
                button->set_active(false);

        uint16_t link_id = BT_LINK0;
        for (nl::node link : world_map["MapLink"])
        {
            if (link_id >= BT_LINK0 + MAX_LINKS) break;
            nl::node link_info = link["link"];
            link_images[link_id] = Texture(link_info["linkImg"]);
            link_maps[link_id] = link_info["linkMap"].get_string();
            ++link_id;
        }

        const nl::node map_image = nl::nx::map["MapHelper.img"]["worldMap"]["mapImage"];
        map_spots.clear();
        for (nl::node list : world_map["MapList"])
        {
            std::string description = list["desc"];
            std::string title = list["title"];
            const auto type = static_cast<uint8_t>(static_cast<int32_t>(list["type"]));
            std::vector<int32_t> map_ids;
            for (nl::node map_no : list["mapNo"])
                map_ids.push_back(map_no);

            bool bolded = !description.empty();
            if (description.empty() && title.empty() && !map_ids.empty())
            {
                const auto info = NxHelper::Map::get_map_info_by_id(map_ids.front());
                description = info.description;
                title = info.full_name;
                bolded = !description.empty();
            }
            map_spots.emplace_back(Point<int16_t>(list["spot"]),
                MapSpot{description, Texture(list["path"]), title, type, Texture(map_image[std::to_string(type)]),
                    bolded, map_ids});
        }
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }
}
