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
#include "../Components/UIIcons.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Gameplay/MapleMap/Npc.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics: card inset, round button diameter, and the card height without a map.
        constexpr double INSET = 6;
        constexpr double BUTTON = 32;
        constexpr double EMPTY_CARD = 64;

        Point<int16_t> scale_map_point(Point<int16_t> point, float scale)
        {
            return {static_cast<int16_t>(point.x() * scale), static_cast<int16_t>(point.y() * scale)};
        }

        Rectangle<int16_t> make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Draw texture scaled into bounds.
        void draw_in(const Texture& texture, const Rectangle<int16_t>& bounds)
        {
            if (bounds.empty()) return;
            texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                bounds.getrb() - bounds.getlt()).with_clip(bounds));
        }

        // HUD_BUTTON circle with a shadowed glyph, centred in its hit box.
        void draw_control(const Rectangle<int16_t>& area, UIIcons::Glyph glyph)
        {
            if (area.empty()) return;
            const auto circle = UIIcons::centered_square(area, Constants::hud_pixels(BUTTON));
            UIStyle::draw_circle(circle, UIStyle::HUD_BUTTON);
            UIIcons::draw_glyph(glyph, circle, Color::WHITE, true);
        }
    }

    UIMiniMap::UIMiniMap(const CharStats& stats)
        : UIDragElement<PosMINIMAP>(Point<int16_t>()),
          mapid(-1),
          has_map(false),
          scale(1),
          stats(stats),
          title(Text::A12B, Text::LEFT, Text::WHITE),
          missing_map(Text::A11M, Text::LEFT, Text::WHITE, "No local map available.")
    {
        // Map entry constructs this inside packet handling, where an asset read must not suspend
        // (WASM Asyncify). Artwork and the map load in the first update(); until then hold the layout rect.
        update_hud_layout();
    }

    void UIMiniMap::load_assets()
    {
        assets_loaded = true;
        nl::node ui_window = nl::nx::ui["UIWindow2.img"];
        map_helper_node = nl::nx::map["MapHelper.img"];
        marker_node = Setting<MiniMapDefaultHelpers>::get().load() && ui_window["MiniMapSimpleMode"] ?
            ui_window["MiniMapSimpleMode"]["DefaultHelper"] :
            map_helper_node["minimap"];
        player_marker = Animation(marker_node["user"]);
    }

    Rectangle<int16_t> UIMiniMap::card() const
    {
        if (!expanded || card_area.empty()) return {};
        const int inset = 2 * Constants::hud_pixels(INSET);
        const auto size = scale_map_point(map_sprite.get_dimensions(), map_sprite_scale);
        if (size.x() <= 0 || size.y() <= 0)
            return make_rect(card_area.l(), card_area.r(), card_area.t(),
                card_area.t() + std::min<int>(card_area.height(), Constants::hud_pixels(EMPTY_CARD)));
        return make_rect(card_area.r() - size.x() - inset, card_area.r(), card_area.t(), card_area.t() + size.y() + inset);
    }

    Rectangle<int16_t> UIMiniMap::canvas() const
    {
        const auto box = card();
        const int inset = Constants::hud_pixels(INSET);
        const auto size = scale_map_point(map_sprite.get_dimensions(), map_sprite_scale);
        if (box.empty() || size.x() <= 0 || size.y() <= 0) return {};
        return make_rect(box.l() + inset, box.l() + inset + size.x(), box.t() + inset, box.t() + inset + size.y());
    }

    void UIMiniMap::draw(float alpha) const
    {
        if (row.empty()) return;
        draw_text_in(title, name_area, Text::RIGHT, Color::WHITE, true);
        draw_control(toggle_area, expanded ? UIIcons::Glyph::CLOSE : UIIcons::Glyph::QUICK_SLOTS);
        draw_control(world_area, UIIcons::Glyph::WORLD_MAP);

        const auto box = card();
        if (box.empty()) return;
        UIStyle::draw_rounded(box, UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG);
        if (const auto map = canvas(); !map.empty())
        {
            draw_in(map_sprite, map);
            if (has_map) draw_map_markers(map.getlt(), map_sprite_scale, alpha, map);
        }
        else
            draw_text_in(missing_map, box, Text::CENTER);
    }

    Rectangle<int16_t> UIMiniMap::get_bounds() const
    {
        const auto box = card();
        if (box.empty()) return row;
        return {std::min(row.l(), box.l()), std::max(row.r(), box.r()), std::min(row.t(), box.t()),
            std::max(row.b(), box.b())};
    }

    bool UIMiniMap::is_in_range(Point<int16_t> cursorpos) const
    {
        return row.contains(cursorpos) || card().contains(cursorpos);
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
        const auto previous = card_area;
        const auto previous_name = name_area;
        row = layout.map_row;
        name_area = layout.map_name;
        toggle_area = layout.minimap_button;
        world_area = layout.worldmap_button;
        card_area = layout.minimap_card;
        dragarea = {};
        position = row.getlt();
        dimension = row.getrb() - row.getlt();
        if (card_area != previous) update_scale();
        if (name_area != previous_name) fit_title();
    }

    bool UIMiniMap::remove_window_cursor(bool, Point<int16_t> cursorpos)
    {
        if (!is_in_range(cursorpos)) UI::get().clear_tooltip(Tooltip::MINIMAP);
        return false;
    }

    void UIMiniMap::show_marker_tooltip(Point<int16_t> cursorpos) const
    {
        const auto map = canvas();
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
        const bool on_toggle = toggle_area.contains(cursorpos);
        const bool on_world = world_area.contains(cursorpos);
        const auto press = UI::get().get_cursor_press_id();
        if (clicked && (on_toggle || on_world) && press != last_press)
        {
            last_press = press;
            if (on_toggle) expanded = !expanded;
            else
            {
                expanded = false;
                UI::get().emplace<UIWorldMap>();
            }
        }
        else if (!on_toggle && !on_world && card().contains(cursorpos))
            show_marker_tooltip(cursorpos);
        return {on_toggle || on_world ? Cursor::CANCLICK : Cursor::IDLE, is_in_range(cursorpos)};
    }

    void UIMiniMap::send_key(int32_t, bool pressed, bool)
    {
        if (pressed) expanded = !expanded;
    }

    void UIMiniMap::update_text()
    {
        NxHelper::Map::MapInfo map_info = NxHelper::Map::get_map_info_by_id(mapid);
        area_name = map_info.name.empty() ? map_info.street_name : map_info.name;
        fit_title();
    }

    void UIMiniMap::fit_title()
    {
        title.change_text(area_name.empty() ? "Map" : area_name);
        fit_text(title, name_area.width());
    }

    void UIMiniMap::update_canvas()
    {
        map_sprite = Texture(map_node["miniMap"]["canvas"]);
        update_scale();
    }

    void UIMiniMap::update_scale()
    {
        const int inset = 2 * Constants::hud_pixels(INSET);
        const auto size = map_sprite.get_dimensions();
        map_sprite_scale = card_area.empty() || size.x() <= 0 || size.y() <= 0 ? 1.0f :
            std::clamp(std::min(static_cast<float>(card_area.width() - inset) / size.x(),
                static_cast<float>(card_area.height() - inset) / size.y()), 0.0f, 1.0f);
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
