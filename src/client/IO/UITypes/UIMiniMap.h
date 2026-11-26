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
#include "../UIDragElement.h"

#include "../../Character/CharStats.h"
#include "../../Gameplay/Stage.h"

#include <utility>
#include <vector>

namespace jrc
{
    // Minimap in the HUD minimap rect, or a launcher and popover under height pressure.
    class UIMiniMap : public UIDragElement<PosMINIMAP>
    {
    public:
        static constexpr Type TYPE = UIElement::MINIMAP;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        explicit UIMiniMap(const CharStats& stats);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        Rectangle<int16_t> get_bounds() const;

        bool remove_window_cursor(bool clicked, Point<int16_t> cursorpos) override;
        CursorResult send_window_cursor(bool clicked, Point<int16_t> cursorpos) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;

    protected:
        std::optional<Rectangle<int16_t>> draw_bounds() const override { return get_bounds(); }

    private:
        static constexpr int16_t CENTER_START_X = 64;
        static constexpr int16_t ML_MR_Y = 17;
        static constexpr int16_t MAX_ADJ = 40;
        // Frame height around the map canvas: header, rails, and bottom edge.
        static constexpr int16_t FRAME_HEIGHT = 27 + MAX_ADJ;

        void load_map();
        void update_text();
        void update_canvas();
        void draw_map_markers(Point<int16_t> origin, float ratio, float alpha,
            const Rectangle<int16_t>& clip = {}) const;
        void update_static_markers();
        void update_hud_layout();
        void draw_collapsed(float alpha) const;
        void update_collapsed_title();
        Rectangle<int16_t> world_button() const;

        int32_t mapid;
        bool has_map;
        int16_t scale;
        nl::node map_node;
        nl::node minimap_node;
        nl::node marker_node;
        nl::node map_helper_node;
        Texture map_sprite;
        Animation player_marker;
        std::vector<Sprite> max_sprites;
        std::vector<std::pair<std::string, Point<int16_t>>> static_marker_info;
        int16_t map_draw_origin_x;
        int16_t map_draw_origin_y;
        float map_sprite_scale = 1.0f;
        Point<int16_t> center_offset;
        Text region_text;
        Text town_text;

        const CharStats& stats;
        Rectangle<int16_t> area;
        Rectangle<int16_t> popover;
        bool collapsed = false;
        bool expanded = false;
        uint64_t last_press = 0;
        std::string area_name;
        Text collapsed_title;
        Text missing_map;
        Texture collapsed_background;
        Texture world_button_art;
    };
}
