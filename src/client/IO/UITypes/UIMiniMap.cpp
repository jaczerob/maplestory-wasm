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
#include "UIMiniMap.h"

#include "UIWorldMap.h"

#include "../UI.h"
#include "../Components/ScrollingNotice.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Gameplay/MapleMap/Npc.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        void truncate_text(Text& label, int16_t max_width)
        {
            if (label.empty() || max_width <= 0 || label.width() <= max_width)
            {
                return;
            }

            std::string text = label.get_text();
            while (!text.empty() && label.width() > max_width)
            {
                text.pop_back();
                label.change_text(text + "..");
            }
        }

        Point<int16_t> scale_map_point(Point<int16_t> point, float scale)
        {
            return {static_cast<int16_t>(point.x() * scale), static_cast<int16_t>(point.y() * scale)};
        }
    }

    UIMiniMap::UIMiniMap(const CharStats& stats)
        : UIDragElement<PosMINIMAP>(Point<int16_t>()),
          mapid(-1),
          has_map(false),
          scale(1),
          region_text(Text::A12B, Text::LEFT, Text::WHITE),
          town_text(Text::A12B, Text::LEFT, Text::WHITE),
          stats(stats)
    {
        if (position.y() < ScrollingNotice::HEIGHT)
        {
            position.set_y(ScrollingNotice::HEIGHT);
        }

        nl::node ui_window = nl::nx::ui["UIWindow2.img"];

        minimap_node = ui_window["MiniMap"];
        map_helper_node = nl::nx::map["MapHelper.img"];

        marker_node = Setting<MiniMapDefaultHelpers>::get().load() && ui_window["MiniMapSimpleMode"] ?
            ui_window["MiniMapSimpleMode"]["DefaultHelper"] :
            map_helper_node["minimap"];

        collapsed_title = {Text::A11B, Text::LEFT, Text::WHITE};
        collapsed_background = minimap_node["MaxMap"]["c"];
        world_button_art = minimap_node["BtMap"]["normal"]["0"];

        player_marker = Animation(marker_node["user"]);
        map_draw_origin_x = 0;
        map_draw_origin_y = 0;
        center_offset = {};

        // Map entry constructs this inside packet handling, where an asset read must not suspend
        // (WASM Asyncify). The canvas loads in the first update(); until then hold the layout rect.
        update_hud_layout();
        dimension = area.getrb() - area.getlt();
    }

    void UIMiniMap::draw(float alpha) const
    {
        if (collapsed)
        {
            draw_collapsed(alpha);
            return;
        }

        for (const Sprite& sprite : max_sprites)
        {
            sprite.draw(position, alpha);
        }

        region_text.draw(position + Point<int16_t>(48, 28));
        town_text.draw(position + Point<int16_t>(48, 14));

        if (has_map)
        {
            draw_map_markers(position + Point<int16_t>(map_draw_origin_x, map_draw_origin_y + MAX_ADJ),
                map_sprite_scale, alpha);
        }

        UIElement::draw(alpha);
    }

    Rectangle<int16_t> UIMiniMap::world_button() const
    {
        const int16_t target = Constants::ui_pixels(44);
        if (popover.width() < target || popover.height() < target) return {};
        const int16_t width = std::min<int16_t>(popover.width(), Constants::ui_pixels(68));
        return {static_cast<int16_t>(popover.r() - width), popover.r(), popover.t(),
            static_cast<int16_t>(popover.t() + target)};
    }

    void UIMiniMap::draw_collapsed(float alpha) const
    {
        const auto draw_in = [](const Texture& texture, const Rectangle<int16_t>& bounds) {
            if (bounds.empty()) return;
            texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                bounds.getrb() - bounds.getlt()).with_clip(bounds));
        };
        if (area.empty()) return;
        draw_in(collapsed_background, area);
        ColorBox(area.width(), area.height(), Geometry::BLACK, 0.65f).draw(area.getlt());
        collapsed_title.draw_clipped({static_cast<int16_t>(area.l() + 6),
            static_cast<int16_t>(area.get_vertical().center() - collapsed_title.height() / 2)},
            {area.t(), area.b()});
        const auto world = world_button();
        if (!expanded || world.empty()) return;
        draw_in(collapsed_background, popover);
        ColorBox(popover.width(), popover.height(), Geometry::BLACK, 0.65f).draw(popover.getlt());
        const auto icon_top = Point<int16_t>(world.get_horizontal().center() - world_button_art.width() / 2,
            world.get_vertical().center() - world_button_art.height() / 2);
        world_button_art.draw(DrawArgument(icon_top + world_button_art.get_origin()).with_clip(world));
        if (!has_map)
        {
            if (popover.height() > world.height())
                missing_map.draw_clipped({static_cast<int16_t>(popover.l() + 6), world.b()}, {world.b(), popover.b()});
            return;
        }

        const int canvas_width = popover.width() - 12;
        const int canvas_height = popover.b() - world.b() - 8;
        if (canvas_width <= 0 || canvas_height <= 0 || map_sprite.width() <= 0 || map_sprite.height() <= 0) return;
        const float ratio = std::min({1.0f, static_cast<float>(canvas_width) / map_sprite.width(),
            static_cast<float>(canvas_height) / map_sprite.height()});
        const auto size = scale_map_point(map_sprite.get_dimensions(), ratio);
        const Point<int16_t> origin(popover.get_horizontal().center() - size.x() / 2,
            world.b() + (canvas_height - size.y()) / 2);
        const Rectangle<int16_t> canvas(origin, origin + size);
        draw_in(map_sprite, canvas);
        draw_map_markers(origin, ratio, alpha, canvas);
    }

    Rectangle<int16_t> UIMiniMap::get_bounds() const
    {
        if (!collapsed) return UIWindow::get_bounds();
        if (!expanded || world_button().empty()) return area;
        return {std::min(area.l(), popover.l()), std::max(area.r(), popover.r()),
            area.t(), std::max(area.b(), popover.b())};
    }

    bool UIMiniMap::is_in_range(Point<int16_t> cursorpos) const
    {
        if (!collapsed) return UIWindow::is_in_range(cursorpos);
        return area.contains(cursorpos) || (expanded && !world_button().empty() && popover.contains(cursorpos));
    }

    void UIMiniMap::update_screen(int16_t, int16_t)
    {
        update_hud_layout();
    }

    void UIMiniMap::update()
    {
        if (Stage::get().get_mapid() != mapid) load_map();

        for (Sprite& sprite : max_sprites)
        {
            sprite.update();
        }

        player_marker.update();
        update_hud_layout();
        UIElement::update();
    }

    void UIMiniMap::load_map()
    {
        mapid = Stage::get().get_mapid();
        map_node = NxHelper::Map::get_map_node_name(mapid);

        nl::node mini_map = map_node["miniMap"];
        has_map = static_cast<bool>(mini_map);

        int32_t mag = mini_map ? static_cast<int32_t>(mini_map["mag"]) : 0;
        scale = 1 << std::max(0, mag);
        center_offset = mini_map ? Point<int16_t>(mini_map["centerX"], mini_map["centerY"]) : Point<int16_t>();

        update_text();
        update_canvas();
        update_static_markers();
    }

    void UIMiniMap::update_hud_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        const bool resized = area.width() != layout.minimap.width() || area.height() != layout.minimap.height();
        const bool changed = area != layout.minimap || popover != layout.minimap_panel ||
            collapsed != layout.minimap_collapsed;
        area = layout.minimap;
        popover = layout.minimap_panel;
        collapsed = layout.minimap_collapsed;
        dragarea = {};
        position = area.getlt();
        if (collapsed && changed) update_collapsed_title();
        else if (!collapsed && resized && mapid >= 0)
        {
            update_text();
            update_canvas();
        }
    }

    bool UIMiniMap::remove_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (collapsed) return false;
        bool removed = UIWindow::remove_window_cursor(clicked, cursorpos);

        if (!is_in_range(cursorpos))
        {
            UI::get().clear_tooltip(Tooltip::MINIMAP);
        }

        return removed;
    }

    UIElement::CursorResult UIMiniMap::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        if (collapsed)
        {
            const auto world = world_button();
            const bool launcher = area.contains(cursorpos);
            const bool open_world = expanded && world.contains(cursorpos);
            const auto press = UI::get().get_cursor_press_id();
            if (clicked && (launcher || open_world) && press != last_press)
            {
                last_press = press;
                if (open_world || world.empty()) UI::get().emplace<UIWorldMap>();
                else expanded = !expanded;
            }
            return {launcher || open_world ? Cursor::CANCLICK : Cursor::IDLE, is_in_range(cursorpos)};
        }

        Point<int16_t> relative = cursorpos - position;
        bool found = false;
        MapObjects* npcs = Stage::get().get_npcs().get_npcs();

        for (auto npc = npcs->begin(); npc != npcs->end(); ++npc)
        {
            Point<int16_t> npc_pos = scale_map_point(
                (npc->second->get_position() + center_offset) / scale, map_sprite_scale) +
                Point<int16_t>(map_draw_origin_x, map_draw_origin_y + MAX_ADJ);
            Rectangle<int16_t> marker_spot(npc_pos - Point<int16_t>(4, 8), npc_pos + Point<int16_t>(4, 8));

            if (marker_spot.contains(relative))
            {
                found = true;

                Npc* map_npc = static_cast<Npc*>(npc->second.get());
                UI::get().show_map(
                    Tooltip::MINIMAP,
                    map_npc->get_name(),
                    map_npc->get_func(),
                    0,
                    false,
                    false
                );
                break;
            }
        }

        if (!found)
        {
            const Animation portal_marker(marker_node["portal"]);
            const auto marker_offset = portal_marker.get_dimensions() / Point<int16_t>(2, 1);
            for (const auto& portal : static_marker_info)
            {
                const auto point = scale_map_point(portal.second, map_sprite_scale) - marker_offset +
                    Point<int16_t>(map_draw_origin_x, map_draw_origin_y + MAX_ADJ);
                Rectangle<int16_t> marker_spot(point, point + Point<int16_t>(8, 8));

                if (marker_spot.contains(relative))
                {
                    int32_t target_mapid = map_node["portal"][portal.first]["tm"];
                    std::string portal_category = NxHelper::Map::get_map_category(target_mapid);
                    std::string target_map_str = std::to_string(target_mapid);
                    std::string target_name = nl::nx::string["Map.img"][portal_category][target_map_str]["mapName"];

                    if (!target_name.empty())
                    {
                        UI::get().show_map(Tooltip::MINIMAP, target_name, "", target_mapid, false, true);
                        found = true;
                        break;
                    }
                }
            }
        }

        if (!found)
        {
            UI::get().clear_tooltip(Tooltip::MINIMAP);
        }

        return UIWindow::send_window_cursor(clicked, cursorpos);
    }

    void UIMiniMap::send_key(int32_t, bool pressed, bool)
    {
        if (!pressed || !collapsed) return;
        if (world_button().empty()) UI::get().emplace<UIWorldMap>();
        else expanded = !expanded;
    }

    void UIMiniMap::update_text()
    {
        NxHelper::Map::MapInfo map_info = NxHelper::Map::get_map_info_by_id(mapid);
        region_text.change_text(map_info.name);
        town_text.change_text(map_info.street_name);
        area_name = map_info.name.empty() ? map_info.street_name : map_info.name;
        const int16_t header_width = area.width() - 48 - 10;
        truncate_text(region_text, header_width);
        truncate_text(town_text, header_width);
        if (collapsed) update_collapsed_title();
    }

    void UIMiniMap::update_collapsed_title()
    {
        collapsed_title.change_text(area_name.empty() ? "Map" : area_name);
        truncate_text(collapsed_title, area.width() - 12);
        // Text layout never finishes wrapping to a width narrower than a glyph; skip unusable popovers.
        if (!world_button().empty())
            missing_map = {Text::A11M, Text::LEFT, Text::WHITE, "No local map available.",
                static_cast<uint16_t>(popover.width() - 12), false};
    }

    void UIMiniMap::update_canvas()
    {
        max_sprites.clear();

        nl::node max_src = minimap_node["MaxMap"];
        nl::node middle_center = minimap_node["MaxMap"]["c"];

        map_sprite = Texture(map_node["miniMap"]["canvas"]);
        Point<int16_t> map_dimensions = map_sprite.get_dimensions();

        const int16_t window_width = std::max<int16_t>(128, area.width());
        const int16_t canvas_width = static_cast<int16_t>(window_width - 20);
        const int16_t canvas_height = static_cast<int16_t>(std::max(20, area.height() - FRAME_HEIGHT));
        map_sprite_scale = std::min({1.0f,
            map_dimensions.x() > 0 ? static_cast<float>(canvas_width) / map_dimensions.x() : 1.0f,
            map_dimensions.y() > 0 ? static_cast<float>(canvas_height) / map_dimensions.y() : 1.0f});
        const int16_t scaled_map_width = static_cast<int16_t>(map_dimensions.x() * map_sprite_scale);
        const int16_t scaled_map_height = static_cast<int16_t>(map_dimensions.y() * map_sprite_scale);
        int16_t c_stretch = std::max<int16_t>(0, window_width - 128);
        int16_t ur_x_offset = CENTER_START_X + c_stretch;

        map_draw_origin_x = std::max<int16_t>(10, window_width / 2 - scaled_map_width / 2);

        int16_t m_stretch = 5;
        int16_t down_y_offset = 22;
        if (scaled_map_height > 20)
        {
            m_stretch = scaled_map_height - 17;
            down_y_offset = 17 + m_stretch;
            map_draw_origin_y = 20;
        }
        else
        {
            m_stretch = 5;
            down_y_offset = 17 + m_stretch;
            map_draw_origin_y = 10 + m_stretch - scaled_map_height;
        }

        const int16_t middle_right_x = ur_x_offset + 55;

        max_sprites.emplace_back(middle_center, DrawArgument(Point<int16_t>(7, 50), Point<int16_t>(c_stretch + 114, m_stretch + 27)));
        if (has_map)
        {
            max_sprites.emplace_back(map_node["miniMap"]["canvas"],
                DrawArgument(Point<int16_t>(map_draw_origin_x, map_draw_origin_y + MAX_ADJ), map_sprite_scale, map_sprite_scale));
        }

        max_sprites.emplace_back(max_src["w"], DrawArgument(Point<int16_t>(0, ML_MR_Y + MAX_ADJ), Point<int16_t>(0, m_stretch)));
        max_sprites.emplace_back(max_src["e"], DrawArgument(Point<int16_t>(middle_right_x, ML_MR_Y + MAX_ADJ), Point<int16_t>(0, m_stretch)));
        max_sprites.emplace_back(max_src["n"], DrawArgument(Point<int16_t>(CENTER_START_X, 0), Point<int16_t>(c_stretch, 0)));
        max_sprites.emplace_back(max_src["nw"], DrawArgument(Point<int16_t>(0, 0)));
        max_sprites.emplace_back(max_src["ne"], DrawArgument(Point<int16_t>(ur_x_offset, 0)));
        max_sprites.emplace_back(max_src["s"], DrawArgument(Point<int16_t>(CENTER_START_X, down_y_offset + MAX_ADJ + 18), Point<int16_t>(c_stretch, 0)));
        max_sprites.emplace_back(max_src["sw"], DrawArgument(Point<int16_t>(0, down_y_offset + MAX_ADJ)));
        max_sprites.emplace_back(max_src["se"], DrawArgument(Point<int16_t>(ur_x_offset, down_y_offset + MAX_ADJ)));
        max_sprites.emplace_back(map_helper_node["mark"][map_node["info"]["mapMark"]], DrawArgument(Point<int16_t>(7, 17)));

        dimension = Point<int16_t>(ur_x_offset + 64, down_y_offset + 27 + MAX_ADJ);
    }

    void UIMiniMap::draw_map_markers(Point<int16_t> origin, float ratio, float alpha,
        const Rectangle<int16_t>& clip) const
    {
        const auto draw_marker = [&](const Animation& marker, Point<int16_t> map_pos) {
            const auto offset = marker.get_dimensions() / Point<int16_t>(2, 1);
            const DrawArgument draw(origin + scale_map_point(map_pos, ratio) - offset);
            marker.draw(clip.empty() ? draw : draw.with_clip(clip), alpha);
        };
        const Animation portal_marker(marker_node["portal"]);
        for (const auto& portal : static_marker_info) draw_marker(portal_marker, portal.second);

        Animation npc_marker(marker_node["npc"]);

        MapObjects* npcs = Stage::get().get_npcs().get_npcs();
        for (auto npc = npcs->begin(); npc != npcs->end(); ++npc)
        {
            Point<int16_t> npc_pos = npc->second->get_position();
            draw_marker(npc_marker, (npc_pos + center_offset) / scale);
        }

        Animation other_marker(marker_node["another"]);

        MapObjects* chars = Stage::get().get_chars().get_chars();
        for (auto chr = chars->begin(); chr != chars->end(); ++chr)
        {
            Point<int16_t> chr_pos = chr->second->get_position();
            draw_marker(other_marker, (chr_pos + center_offset) / scale);
        }

        Point<int16_t> player_pos = Stage::get().get_player().get_position();
        draw_marker(player_marker, (player_pos + center_offset) / scale);
    }

    void UIMiniMap::update_static_markers()
    {
        static_marker_info.clear();

        if (!has_map)
        {
            return;
        }

        for (nl::node portal : map_node["portal"])
        {
            int32_t portal_type = portal["pt"];
            if (portal_type == 2)
            {
                const auto marker_pos = (Point<int16_t>(portal["x"], portal["y"]) + center_offset) / scale;
                static_marker_info.emplace_back(portal.name(), marker_pos);
            }
        }
    }
}
