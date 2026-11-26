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
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Gameplay/MapleMap/Npc.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t PAD = 6;
        constexpr int16_t CELL_INSET = 3;
        // Narrowest wrap width; Text layout cannot wrap below one glyph.
        constexpr int16_t MIN_TEXT_WIDTH = 40;

        Point<int16_t> scale_map_point(Point<int16_t> point, float scale)
        {
            return {static_cast<int16_t>(point.x() * scale), static_cast<int16_t>(point.y() * scale)};
        }

        Rectangle<int16_t> make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        Rectangle<int16_t> inset(const Rectangle<int16_t>& rect, int amount)
        {
            return make_rect(rect.l() + amount, rect.r() - amount, rect.t() + amount, rect.b() - amount);
        }

        // Draw texture scaled into bounds.
        void draw_in(const Texture& texture, const Rectangle<int16_t>& bounds)
        {
            if (bounds.empty()) return;
            texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                bounds.getrb() - bounds.getlt()).with_clip(bounds));
        }

        int16_t centered(int start, int extent, int size)
        {
            return static_cast<int16_t>(start + (extent - size) / 2);
        }
    }

    UIMiniMap::UIMiniMap(const CharStats& stats)
        : UIDragElement<PosMINIMAP>(Point<int16_t>()),
          mapid(-1),
          has_map(false),
          scale(1),
          stats(stats),
          title(Text::A12B, Text::LEFT, Text::WHITE),
          collapsed_title(Text::A12B, Text::LEFT, Text::WHITE),
          glyph_collapse(Text::A13B, Text::LEFT, Text::WHITE, "-"),
          glyph_expand(Text::A13B, Text::LEFT, Text::WHITE, "+"),
          glyph_close(Text::A13B, Text::LEFT, Text::WHITE, "x")
    {
        // Map entry constructs this inside packet handling, where an asset read must not suspend
        // (WASM Asyncify). Artwork and the map load in the first update(); until then hold the layout rect.
        update_hud_layout();
    }

    void UIMiniMap::load_assets()
    {
        assets_loaded = true;
        nl::node ui_window = nl::nx::ui["UIWindow2.img"];
        minimap_node = ui_window["MiniMap"];
        map_helper_node = nl::nx::map["MapHelper.img"];
        marker_node = Setting<MiniMapDefaultHelpers>::get().load() && ui_window["MiniMapSimpleMode"] ?
            ui_window["MiniMapSimpleMode"]["DefaultHelper"] :
            map_helper_node["minimap"];
        world_button_art = minimap_node["BtMap"]["normal"]["0"];
        player_marker = Animation(marker_node["user"]);
    }

    UIMiniMap::Parts UIMiniMap::parts(const Rectangle<int16_t>& panel) const
    {
        Parts result;
        if (panel.empty()) return result;
        const int target = Constants::ui_pixels(44);
        const int header = std::min<int>(panel.height(), std::max<int>(Constants::ui_pixels(28), 22));
        const int cell = std::min(target, panel.width() / 4);
        result.toggle = make_rect(panel.r() - cell, panel.r(), panel.t(), panel.t() + header);
        const bool has_world = panel.width() >= 3 * target;
        if (has_world) result.world = make_rect(panel.r() - 2 * cell, panel.r() - cell, panel.t(), panel.t() + header);
        const int controls = has_world ? 2 * cell : cell;
        result.name = make_rect(panel.l() + PAD, panel.r() - controls - PAD, panel.t(), panel.t() + header);
        result.canvas_box = make_rect(panel.l() + PAD, panel.r() - PAD, panel.t() + header + PAD / 2, panel.b() - PAD);
        return result;
    }

    Rectangle<int16_t> UIMiniMap::open_panel() const
    {
        return collapsed ? popover : area;
    }

    Rectangle<int16_t> UIMiniMap::canvas(const Rectangle<int16_t>& panel) const
    {
        const auto box = parts(panel).canvas_box;
        if (box.empty() || map_sprite.width() <= 0 || map_sprite.height() <= 0) return {};
        const auto size = scale_map_point(map_sprite.get_dimensions(), map_sprite_scale);
        if (size.x() <= 0 || size.y() <= 0) return {};
        const Point<int16_t> origin(centered(box.l(), box.width(), size.x()), centered(box.t(), box.height(), size.y()));
        return {origin, origin + size};
    }

    void UIMiniMap::draw(float alpha) const
    {
        if (area.empty()) return;
        if (!collapsed)
        {
            draw_panel_contents(area, glyph_collapse, alpha);
            return;
        }
        draw_launcher();
        if (expanded && !popover.empty()) draw_panel_contents(popover, glyph_close, alpha);
    }

    void UIMiniMap::draw_launcher() const
    {
        UIStyle::draw_panel(area, UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        collapsed_title.draw({static_cast<int16_t>(area.l() + PAD),
            centered(area.t(), area.height(), collapsed_title.height())});
        glyph_expand.draw({static_cast<int16_t>(area.r() - PAD - glyph_expand.width()),
            centered(area.t(), area.height(), glyph_expand.height())});
    }

    void UIMiniMap::draw_panel_contents(const Rectangle<int16_t>& panel, const Text& toggle_glyph, float alpha) const
    {
        UIStyle::draw_panel(panel, UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        const auto part = parts(panel);
        title.draw({part.name.l(), centered(part.toggle.t(), part.toggle.height(), title.height())});

        const auto button = [](const Rectangle<int16_t>& cell) {
            const auto face = inset(cell, CELL_INSET);
            UIStyle::draw_panel(face, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::ACCENT);
            return face;
        };
        const auto toggle = button(part.toggle);
        toggle_glyph.draw({static_cast<int16_t>(toggle.get_horizontal().center() - toggle_glyph.width() / 2),
            centered(toggle.t(), toggle.height(), toggle_glyph.height())});
        if (!part.world.empty())
        {
            const auto world = button(part.world);
            const Point<int16_t> icon(world.get_horizontal().center() - world_button_art.width() / 2,
                world.get_vertical().center() - world_button_art.height() / 2);
            world_button_art.draw(DrawArgument(icon + world_button_art.get_origin()).with_clip(world));
        }

        if (part.canvas_box.empty()) return;
        UIStyle::draw_panel(part.canvas_box, UIStyle::CELL_RADIUS, UIStyle::CELL, Color());
        const auto map = canvas(panel);
        if (map.empty())
        {
            if (!has_map) missing_map.draw({static_cast<int16_t>(part.canvas_box.l() + PAD),
                static_cast<int16_t>(part.canvas_box.t() + PAD)});
            return;
        }
        draw_in(map_sprite, map);
        if (has_map) draw_map_markers(map.getlt(), map_sprite_scale, alpha, map);
    }

    Rectangle<int16_t> UIMiniMap::get_bounds() const
    {
        if (!collapsed || !expanded || popover.empty()) return area;
        return {std::min(area.l(), popover.l()), std::max(area.r(), popover.r()),
            std::min(area.t(), popover.t()), std::max(area.b(), popover.b())};
    }

    bool UIMiniMap::is_in_range(Point<int16_t> cursorpos) const
    {
        if (area.contains(cursorpos)) return true;
        return collapsed && expanded && popover.contains(cursorpos);
    }

    void UIMiniMap::update_screen(int16_t, int16_t)
    {
        update_hud_layout();
    }

    void UIMiniMap::update()
    {
        if (!assets_loaded) load_assets();
        if (Stage::get().get_mapid() != mapid) load_map();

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
        const auto previous_area = area;
        const auto previous_popover = popover;
        const bool was_collapsed = collapsed;

        forced = layout.minimap_collapsed;
        collapsed = forced || user_collapsed;
        area = layout.minimap;
        popover = forced ? layout.minimap_panel : Rectangle<int16_t>();
        if (collapsed && !forced && !area.empty())
            area = make_rect(area.l(), area.r(), area.t(), area.t() + std::min<int>(area.height(), Constants::ui_pixels(44)));
        if (!forced) expanded = false;
        dragarea = {};
        position = area.getlt();
        dimension = area.getrb() - area.getlt();

        if (area != previous_area || popover != previous_popover || collapsed != was_collapsed)
        {
            fit_labels();
            update_scale();
        }
    }

    bool UIMiniMap::remove_window_cursor(bool, Point<int16_t> cursorpos)
    {
        if (!is_in_range(cursorpos)) UI::get().clear_tooltip(Tooltip::MINIMAP);
        return false;
    }

    void UIMiniMap::press_launcher()
    {
        if (forced)
        {
            expanded = !expanded;
            return;
        }
        user_collapsed = false;
        update_hud_layout();
    }

    void UIMiniMap::press_toggle()
    {
        if (collapsed)
        {
            expanded = false;
            return;
        }
        user_collapsed = true;
        update_hud_layout();
    }

    void UIMiniMap::show_marker_tooltip(Point<int16_t> cursorpos) const
    {
        const auto map = canvas(open_panel());
        if (!has_map || map.empty() || !map.contains(cursorpos))
        {
            UI::get().clear_tooltip(Tooltip::MINIMAP);
            return;
        }

        MapObjects* npcs = Stage::get().get_npcs().get_npcs();
        for (auto npc = npcs->begin(); npc != npcs->end(); ++npc)
        {
            Point<int16_t> npc_pos = scale_map_point(
                (npc->second->get_position() + center_offset) / scale, map_sprite_scale) + map.getlt();
            Rectangle<int16_t> marker_spot(npc_pos - Point<int16_t>(4, 8), npc_pos + Point<int16_t>(4, 8));

            if (marker_spot.contains(cursorpos))
            {
                Npc* map_npc = static_cast<Npc*>(npc->second.get());
                UI::get().show_map(Tooltip::MINIMAP, map_npc->get_name(), map_npc->get_func(), 0, false, false);
                return;
            }
        }

        const Animation portal_marker(marker_node["portal"]);
        const auto marker_offset = portal_marker.get_dimensions() / Point<int16_t>(2, 1);
        for (const auto& portal : static_marker_info)
        {
            const auto point = scale_map_point(portal.second, map_sprite_scale) - marker_offset + map.getlt();
            Rectangle<int16_t> marker_spot(point, point + Point<int16_t>(8, 8));
            if (!marker_spot.contains(cursorpos)) continue;

            int32_t target_mapid = map_node["portal"][portal.first]["tm"];
            std::string portal_category = NxHelper::Map::get_map_category(target_mapid);
            std::string target_map_str = std::to_string(target_mapid);
            std::string target_name = nl::nx::string["Map.img"][portal_category][target_map_str]["mapName"];
            if (!target_name.empty())
            {
                UI::get().show_map(Tooltip::MINIMAP, target_name, "", target_mapid, false, true);
                return;
            }
        }
        UI::get().clear_tooltip(Tooltip::MINIMAP);
    }

    UIElement::CursorResult UIMiniMap::send_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        const bool launcher = collapsed && area.contains(cursorpos);
        const auto open = collapsed ? (expanded ? popover : Rectangle<int16_t>()) : area;
        const auto part = parts(open);
        const bool on_world = part.world.contains(cursorpos);
        const bool on_toggle = part.toggle.contains(cursorpos);
        const bool control = launcher || on_world || on_toggle;
        const bool claimed = is_in_range(cursorpos);

        const auto press = UI::get().get_cursor_press_id();
        if (clicked && control && press != last_press)
        {
            last_press = press;
            if (launcher) press_launcher();
            else if (on_world)
            {
                expanded = false;
                UI::get().emplace<UIWorldMap>();
            }
            else press_toggle();
        }
        else if (!control && open.contains(cursorpos))
            show_marker_tooltip(cursorpos);
        return {control ? Cursor::CANCLICK : Cursor::IDLE, claimed};
    }

    void UIMiniMap::send_key(int32_t, bool pressed, bool)
    {
        if (pressed && collapsed) press_launcher();
    }

    void UIMiniMap::update_text()
    {
        NxHelper::Map::MapInfo map_info = NxHelper::Map::get_map_info_by_id(mapid);
        area_name = map_info.name.empty() ? map_info.street_name : map_info.name;
        fit_labels();
    }

    void UIMiniMap::fit_labels()
    {
        const std::string text = area_name.empty() ? "Map" : area_name;
        title.change_text(text);
        fit_text(title, parts(open_panel()).name.width());
        collapsed_title.change_text(text);
        fit_text(collapsed_title, area.width() - 3 * PAD - glyph_expand.width());

        const auto box = parts(open_panel()).canvas_box;
        missing_map = box.width() - 2 * PAD >= MIN_TEXT_WIDTH ?
            Text(Text::A11M, Text::LEFT, Text::WHITE, "No local map available.",
                static_cast<uint16_t>(box.width() - 2 * PAD), false) : Text();
    }

    void UIMiniMap::update_canvas()
    {
        map_sprite = Texture(map_node["miniMap"]["canvas"]);
        update_scale();
    }

    void UIMiniMap::update_scale()
    {
        const auto box = parts(open_panel()).canvas_box;
        const auto size = map_sprite.get_dimensions();
        map_sprite_scale = box.empty() || size.x() <= 0 || size.y() <= 0 ? 1.0f :
            std::min({1.0f, static_cast<float>(box.width()) / size.x(), static_cast<float>(box.height()) / size.y()});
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
