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
#include "../Components/UIIcons.h"

#include "../../Character/CharStats.h"
#include "../../Gameplay/Stage.h"

#include <utility>
#include <vector>

namespace jrc
{
    // Rounded minimap panel in the HUD minimap rect. The user toggle or height pressure
    // collapses it to a launcher showing the area name; the launcher opens a popover.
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
        // Full-width name header, round controls over the map's top-right corner, and the map area.
        struct Parts
        {
            Rectangle<int16_t> name;
            Rectangle<int16_t> world;
            Rectangle<int16_t> toggle;
            Rectangle<int16_t> canvas_box;
        };

        void load_map();
        void update_text();
        void fit_labels();
        void load_assets();
        void update_canvas();
        void update_scale();
        void update_static_markers();
        void update_hud_layout();
        void draw_launcher() const;
        void draw_panel_contents(const Rectangle<int16_t>& panel, UIIcons::Glyph toggle_glyph, float alpha) const;
        void draw_map_markers(Point<int16_t> origin, float ratio, float alpha,
            const Rectangle<int16_t>& clip = {}) const;
        void press_launcher();
        void press_toggle();
        void show_marker_tooltip(Point<int16_t> cursorpos) const;
        Parts parts(const Rectangle<int16_t>& panel) const;
        Rectangle<int16_t> open_panel() const;
        // Launcher square holding the expand glyph.
        Rectangle<int16_t> expand_area() const;
        Rectangle<int16_t> canvas(const Rectangle<int16_t>& panel) const;

        int32_t mapid;
        bool has_map;
        int16_t scale;
        nl::node map_node;
        nl::node marker_node;
        nl::node map_helper_node;
        Texture map_sprite;
        Animation player_marker;
        std::vector<std::pair<std::string, Point<int16_t>>> static_marker_info;
        float map_sprite_scale = 1.0f;
        Point<int16_t> center_offset;

        const CharStats& stats;
        Rectangle<int16_t> area;
        Rectangle<int16_t> popover;
        bool collapsed = false;
        bool forced = false;
        bool user_collapsed = false;
        bool expanded = false;
        bool assets_loaded = false;
        uint64_t last_press = 0;
        std::string area_name;
        Text title;
        Text collapsed_title;
        Text missing_map;
    };
}
