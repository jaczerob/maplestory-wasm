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
#include "../Components/MapleButton.h"

#include "../../Gameplay/Stage.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cmath>

namespace jrc
{
    UIWorldMap::UIWorldMap()
        : UIDragElement<PosMAP>(Point<int16_t>()),
          search(true),
          show_path_img(false),
          mapid(-1),
          search_text_dim(82, 14)
    {
        nl::node close = nl::nx::ui["Basic.img"]["BtClose3"];
        nl::node world_map = nl::nx::ui["UIWindow2.img"]["WorldMap"];
        nl::node world_map_search = world_map["WorldMapSearch"];
        nl::node border = world_map["Border"]["0"];
        nl::node background = world_map_search["backgrnd"];
        nl::node helper = nl::nx::map["MapHelper.img"]["worldMap"];

        border_texture = border;

        cur_pos = helper["curPos"];
        for (size_t i = 0; i < MAPSPOT_TYPE_MAX; ++i)
        {
            npc_pos[i] = helper["npcPos" + std::to_string(i)];
        }

        search_background = background;
        search_notice = world_map_search["notice"];

        bg_dimensions = border_texture.get_dimensions();
        bg_search_dimensions = search_background.get_dimensions();
        background_dimensions = Point<int16_t>(bg_dimensions.x(), 0);
        base_position = Point<int16_t>(bg_dimensions.x() / 2, bg_dimensions.y() / 2 + 15);

        buttons[BT_CLOSE] = std::make_unique<MapleButton>(close);
        buttons[BT_SEARCH] = std::make_unique<MapleButton>(world_map["BtSearch"]);
        buttons[BT_AUTOFLY] = std::make_unique<MapleButton>(world_map["BtAutoFly_1"]);
        buttons[BT_NAVIREG] = std::make_unique<MapleButton>(world_map["BtNaviRegister"]);
        buttons[BT_SEARCH_CLOSE] = std::make_unique<MapleButton>(close);
        buttons[BT_ALLSEARCH] = std::make_unique<MapleButton>(world_map_search["BtAllsearch"]);
        buttons[BT_BACK] = std::make_unique<MapleButton>(world_map["BtBefore"]);
        for (const auto& [id, button] : buttons)
            button_art[id] = button->bounds({});

        Point<int16_t> search_pos = background_dimensions + Point<int16_t>(13, 25);
        search_text = Textfield(
            Text::A11M,
            Text::LEFT,
            Text::BLACK,
            Rectangle<int16_t>(search_pos, search_pos + search_text_dim),
            8
        );
        search_text.set_browser_input(Textfield::BrowserInput::Text);

        set_search(true);
    }

    void UIWorldMap::draw(float alpha) const
    {
        border_texture.draw(map_draw());

        if (search)
        {
            search_background.draw(map_draw(background_dimensions));
            search_notice.draw(map_draw(background_dimensions));
            search_text.draw(position);
        }

        base_img.draw(map_draw(base_position));

        for (const auto& entry : buttons)
        {
            if (entry.first >= BT_LINK0 && entry.second && entry.second->get_state() == Button::MOUSEOVER)
            {
                auto image = link_images.find(entry.first);
                if (image != link_images.end())
                {
                    image->second.draw(map_draw(base_position));
                    break;
                }
            }
        }

        if (show_path_img)
        {
            path_img.draw(map_draw(base_position));
        }

        bool found = false;
        for (const auto& spot : map_spots)
        {
            const auto marker = map_draw(base_position + spot.first);
            spot.second.marker.draw(marker);

            if (found)
            {
                continue;
            }

            for (int32_t spot_mapid : spot.second.map_ids)
            {
                if (spot_mapid == mapid)
                {
                    found = true;
                    if (spot.second.type < MAPSPOT_TYPE_MAX)
                    {
                        npc_pos[spot.second.type].draw(marker, alpha);
                    }
                    cur_pos.draw(marker, alpha);
                    break;
                }
            }
        }

        UIElement::draw_buttons(alpha);
    }

    void UIWorldMap::update_screen(int16_t, int16_t)
    {
        const auto& usable = Constants::usable_ui();
        const int16_t full_width = bg_dimensions.x() + (search ? bg_search_dimensions.x() : 0);
        const bool keyboard_open = Constants::touch_first() && search_text.get_state() == Textfield::FOCUSED &&
            usable.height() < 240;
        const auto width_scale = usable.width() / static_cast<float>(std::max<int16_t>(1, full_width));
        const auto height_scale = usable.height() / static_cast<float>(std::max<int16_t>(1, bg_dimensions.y()));
        scale = std::min({1.0f, width_scale, keyboard_open ? scale : height_scale});
        dimension = scaled({full_width, bg_dimensions.y()});
        dragarea = Point<int16_t>(dimension.x(), std::min<int16_t>(20, scaled({0, 24}).y()));

        const Point<int16_t> close_pos(bg_dimensions.x() - 22, 4);
        const std::array<Point<int16_t>, BT_LINK0> anchors = {
            close_pos, {}, {}, {}, background_dimensions, close_pos + Point<int16_t>(bg_search_dimensions.x(), 0), {}};
        for (uint16_t id = 0; id < BT_LINK0; ++id)
        {
            const auto& art = button_art[id];
            auto* button = static_cast<MapleButton*>(buttons[id].get());
            button->set_position(scaled(anchors[id] + art.getlt()) - art.getlt());
            button->set_size(scaled({art.width(), art.height()}));
        }
        buttons[BT_BACK]->set_active(Constants::touch_first() && !parent_map.empty());
        for (const auto& [id, image] : link_images)
        {
            const auto start = base_position - image.get_origin();
            const auto scaled_start = scaled(start);
            auto& link = buttons[id];
            if (!link) link = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
            static_cast<AreaButton*>(link.get())->set_size(scaled(start + image.get_dimensions()) - scaled_start);
            link->set_position(scaled_start);
            link->set_active(true);
            link->set_state(Button::NORMAL);
        }
        const auto search_start = background_dimensions + Point<int16_t>(13, 25);
        const auto field_start = scaled(search_start);
        auto field_end = scaled(search_start + search_text_dim);
        if (Constants::touch_first()) field_end.set_y(std::max<int16_t>(field_end.y(), field_start.y() + 24));
        search_text.set_bounds({field_start, field_end});
        keep_on_screen();
        search_text.update(position);
    }

    void UIWorldMap::update()
    {
        int32_t current_mapid = Stage::get().get_mapid();
        if (current_mapid != mapid)
        {
            mapid = current_mapid;

            int32_t prefix = mapid / 10000000;
            user_map = "WorldMap0" + std::to_string(prefix);
            update_world(user_map);
        }

        search_text.update(position);

        for (size_t i = 0; i < MAPSPOT_TYPE_MAX; ++i)
        {
            npc_pos[i].update();
        }

        cur_pos.update();
        UIElement::update();
    }

    void UIWorldMap::toggle_active()
    {
        bool was_active = active;
        UIElement::toggle_active();

        if (was_active && !active && search_text.get_state() == Textfield::FOCUSED)
        {
            search_text.set_state(Textfield::NORMAL);
        }

        if (!active)
        {
            set_search(true);
            update_world(user_map);
        }
    }

    bool UIWorldMap::remove_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        bool removed = UIWindow::remove_window_cursor(clicked, cursorpos);

        if (!is_in_range(cursorpos))
        {
            UI::get().clear_tooltip(Tooltip::WORLDMAP);
            show_path_img = false;
        }

        return removed;
    }

    UIElement::CursorResult UIWorldMap::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        Cursor::State text_state = search_text.send_cursor(cursorpos, clicked);
        if (text_state != Cursor::IDLE)
        {
            return { text_state, true };
        }

        show_path_img = false;
        const MapSpot* nearest = nullptr;
        int64_t nearest_distance = 0;
        for (const auto& path : map_spots)
        {
            const auto center = position + scaled(path.first + base_position);
            const auto marker_lt = center - scaled({10, 10});
            const auto marker_rb = marker_lt + scaled(path.second.marker.get_dimensions());
            const auto radius = Constants::ui_pixels(15);
            const int64_t dx = cursorpos.x() - center.x(), dy = cursorpos.y() - center.y();
            const int64_t distance = dx * dx + dy * dy;
            const bool hit = Constants::touch_first() ? distance <= radius * radius :
                Rectangle<int16_t>(marker_lt, marker_rb).contains(cursorpos);
            if (!hit || (nearest && distance >= nearest_distance)) continue;
            nearest = &path.second;
            nearest_distance = distance;
        }
        if (nearest && (!clicked || Constants::touch_first()))
        {
            path_img = nearest->path;
            show_path_img = path_img.is_valid();
            UI::get().show_map(Tooltip::WORLDMAP, nearest->title, nearest->description,
                nearest->map_ids.empty() ? 0 : nearest->map_ids.front(), nearest->bolded, false);
        }

        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    void UIWorldMap::send_key(int32_t, bool pressed, bool escape)
    {
        if (!pressed || !escape)
        {
            return;
        }

        if (search)
        {
            set_search(false);
        }
        else if (parent_map.empty())
        {
            toggle_active();
        }
        else
        {
            update_world(parent_map);
        }
    }

    Button::State UIWorldMap::button_pressed(uint16_t buttonid)
    {
        if (buttonid >= BT_LINK0)
        {
            auto iter = link_maps.find(buttonid);
            if (iter != link_maps.end())
            {
                update_world(iter->second);
            }
            return Button::IDENTITY;
        }

        switch (buttonid)
        {
        case BT_CLOSE:
            toggle_active();
            return Button::NORMAL;
        case BT_SEARCH:
            set_search(!search);
            return Button::NORMAL;
        case BT_SEARCH_CLOSE:
            set_search(false);
            return Button::NORMAL;
        case BT_BACK:
            if (!parent_map.empty()) update_world(parent_map);
            return Button::NORMAL;
        default:
            return Button::DISABLED;
        }
    }

    void UIWorldMap::set_search(bool enable)
    {
        search = enable;
        buttons[BT_SEARCH_CLOSE]->set_active(enable);
        buttons[BT_ALLSEARCH]->set_active(enable);
        search_text.set_state(enable ? Textfield::NORMAL : Textfield::DISABLED);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIWorldMap::update_world(const std::string& map)
    {
        nl::node world_map = nl::nx::map["WorldMap"][map + ".img"];
        if (!world_map)
        {
            world_map = nl::nx::map["WorldMap"]["WorldMap.img"];
        }

        base_img = world_map["BaseImg"][0];
        parent_map = world_map["info"]["parentMap"].get_string();

        link_images.clear();
        link_maps.clear();

        for (auto& button : buttons)
        {
            if (button.first >= BT_LINK0 && button.second)
            {
                button.second->set_active(false);
            }
        }

        uint16_t link_id = BT_LINK0;
        for (nl::node link : world_map["MapLink"])
        {
            if (link_id > BT_LINK9)
            {
                break;
            }

            nl::node link_info = link["link"];
            Texture link_image = link_info["linkImg"];

            link_images[link_id] = link_image;
            link_maps[link_id] = link_info["linkMap"].get_string();
            ++link_id;
        }

        nl::node map_image = nl::nx::map["MapHelper.img"]["worldMap"]["mapImage"];
        map_spots.clear();

        for (nl::node list : world_map["MapList"])
        {
            std::string description = list["desc"];
            std::string title = list["title"];
            uint8_t type = static_cast<uint8_t>(static_cast<int32_t>(list["type"]));
            Texture marker = map_image[std::to_string(type)];

            std::vector<int32_t> map_ids;
            for (nl::node map_no : list["mapNo"])
            {
                map_ids.push_back(map_no);
            }

            bool bolded = !description.empty();

            if (description.empty() && title.empty() && !map_ids.empty())
            {
                NxHelper::Map::MapInfo map_info = NxHelper::Map::get_map_info_by_id(map_ids.front());
                description = map_info.description;
                title = map_info.full_name;
                bolded = !description.empty();
            }

            map_spots.emplace_back(
                Point<int16_t>(list["spot"]),
                MapSpot{
                    description,
                    Texture(list["path"]),
                    title,
                    type,
                    marker,
                    bolded,
                    map_ids
                }
            );
        }
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    Point<int16_t> UIWorldMap::scaled(Point<int16_t> point) const
    {
        return Point<int16_t>(std::lround(point.x() * scale), std::lround(point.y() * scale));
    }

    DrawArgument UIWorldMap::map_draw(Point<int16_t> point) const
    {
        return {position + scaled(point), scale, scale};
    }
}
