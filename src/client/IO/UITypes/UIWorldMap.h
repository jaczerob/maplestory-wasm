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
#include "../Components/PanelShell.h"

#include "../../Graphics/Animation.h"
#include "../../Graphics/Texture.h"

#include <map>
#include <string>
#include <vector>

namespace jrc
{
    // World map panel: the region art scaled into the content area, with markers, region links, and Back.
    class UIWorldMap : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::WORLDMAP;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        UIWorldMap();

        void update() override;
        void toggle_active() override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        static constexpr size_t MAX_LINKS = 10;
        enum Buttons : uint16_t { BT_BACK, BT_LINK0 };

        void close() override;
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        bool at_root() const { return parent_map.empty(); }
        size_t marker_count() const { return map_spots.size(); }
        size_t link_count() const { return link_maps.size(); }
        bool has_current_marker() const { return current_spot() != nullptr; }
        // Screen rectangle of the scaled region art.
        Rectangle<int16_t> map_rect() const;
        // Screen center of a marker.
        Point<int16_t> marker_center(size_t index) const;
        float map_scale() const { return scale; }

    private:
        static constexpr uint8_t MAPSPOT_TYPE_MAX = 4u;

        struct MapSpot
        {
            std::string description;
            Texture path;
            std::string title;
            uint8_t type;
            Texture marker;
            bool bolded;
            std::vector<int32_t> map_ids;
        };

        void update_world(const std::string& parent_map);
        void release();
        const MapSpot* current_spot() const;
        Point<int16_t> scaled(Point<int16_t> point) const;
        DrawArgument map_draw(Point<int16_t> point = {}) const;

        bool loaded = false;
        bool reset_region = true;
        bool show_path_img = false;
        int32_t mapid = -1;
        std::string parent_map;
        std::string user_map;

        Texture frame;
        Texture base_img;
        Texture path_img;

        Animation cur_pos;
        Animation npc_pos[MAPSPOT_TYPE_MAX];

        std::map<uint16_t, Texture> link_images;
        std::map<uint16_t, std::string> link_maps;
        std::vector<std::pair<Point<int16_t>, MapSpot>> map_spots;

        Point<int16_t> logical_size{1, 1};
        Point<int16_t> base_position;
        Point<int16_t> origin;
        float scale = 1.0f;
    };
}
