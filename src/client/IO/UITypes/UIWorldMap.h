#pragma once
#include "../Components/PanelShell.h"

#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <map>
#include <string>
#include <vector>

namespace jrc
{
    // World map: region navigation, the region art on a card with code-drawn markers and region links, and a pane
    // with the selected map's name, description, NPCs, and monsters.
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
        // Navigation rows: the whole world, then the regions it links to.
        static constexpr size_t MAX_REGIONS = 12;
        enum Buttons : uint16_t { BT_LINK0 };

        void close() override;
        void load_art() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        bool at_root() const { return parent_map.empty(); }
        const std::string& shown_map() const { return current_map; }
        size_t region_count() const { return region_maps.size(); }
        size_t marker_count() const { return map_spots.size(); }
        size_t link_count() const { return link_maps.size(); }
        bool has_current_marker() const { return current_spot() >= 0; }
        int selected_marker() const { return selected_spot; }
        // Screen rectangles of the map card, the scaled region art, and the info pane.
        Rectangle<int16_t> card_rect() const { return map_card; }
        Rectangle<int16_t> map_rect() const;
        Rectangle<int16_t> info_rect() const { return info_pane; }
        // Screen center of a marker.
        Point<int16_t> marker_center(size_t index) const;
        float map_scale() const { return scale; }
        // Info pane lines: the selected map's NPC and monster names.
        const std::vector<Text>& npc_lines() const { return npcs; }
        const std::vector<Text>& mob_lines() const { return mobs; }

    private:
        struct MapSpot
        {
            std::string description;
            Texture path;
            std::string title;
            bool bolded;
            std::vector<int32_t> map_ids;
        };

        void update_world(const std::string& world);
        // Selects the navigation row of the shown region, or of its parent.
        void sync_navigation();
        void build_info();
        void release();
        int current_spot() const;
        int spot_at(Point<int16_t> cursorpos) const;
        Point<int16_t> scaled(Point<int16_t> point) const;
        DrawArgument map_draw(Point<int16_t> point = {}) const;

        bool loaded = false;
        bool reset_region = true;
        bool syncing = false;
        bool show_path_img = false;
        int32_t mapid = -1;
        std::string current_map;
        std::string parent_map;
        std::string user_map;

        Texture base_img;
        Texture path_img;

        std::vector<std::string> region_maps;
        std::vector<std::string> region_names;
        Text region_label;
        std::map<uint16_t, Texture> link_images;
        std::map<uint16_t, std::string> link_maps;
        std::vector<std::pair<Point<int16_t>, MapSpot>> map_spots;
        int selected_spot = -1;
        int info_spot = -2;
        uint64_t marker_press = 0;

        Text info_title;
        Text info_description;
        Text npc_heading;
        Text mob_heading;
        std::vector<Text> npcs;
        std::vector<Text> mobs;

        Rectangle<int16_t> map_card;
        Rectangle<int16_t> info_pane;
        Point<int16_t> logical_size{1, 1};
        Point<int16_t> base_position;
        Point<int16_t> origin;
        float scale = 1.0f;
    };
}
