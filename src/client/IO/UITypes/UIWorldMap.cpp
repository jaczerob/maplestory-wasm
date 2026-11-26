#include "UIWorldMap.h"

#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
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
        using Rect = Rectangle<int16_t>;

        // The region art is drawn around this offset below the middle of the frame art.
        constexpr int16_t BASE_OFFSET = 15;
        // CSS pixel metrics.
        constexpr double PAD = 12;
        constexpr double INSET = 6;
        constexpr double GAP = 8;
        constexpr double MARKER = 14;
        constexpr double SELECTION = 22;
        constexpr double HIT = 12;
        constexpr double TOUCH_HIT = 22;
        constexpr double CHIP = 28;
        constexpr double BAND = 36;
        constexpr double LINE = 20;
        constexpr double TITLE = 24;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        Rect around(Point<int16_t> center, int size)
        {
            return make_rect(center.x() - size / 2, center.x() - size / 2 + size, center.y() - size / 2,
                center.y() - size / 2 + size);
        }
    }

    UIWorldMap::UIWorldMap()
        : UIPanel("Map", std::vector<std::string>(MAX_REGIONS), NAVIGATION),
          region_label(Text::A12B, Text::LEFT, Text::WHITE), info_title(Text::A13B, Text::LEFT, Text::WHITE),
          npc_heading(Text::A12B, Text::LEFT, Text::WHITE, "NPCs"), mob_heading(Text::A12B, Text::LEFT, Text::WHITE, "Monsters")
    {
        // Regions come from the world map data, which loads on the first update.
        for (size_t tab = 0; tab < MAX_REGIONS; ++tab)
            set_tab_visible(tab, false);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIWorldMap::load_art()
    {
        // The frame art only gives the size of the region's coordinate space.
        const Texture frame(nl::nx::ui["UIWindow2.img"]["WorldMap"]["Border"]["0"]);
        logical_size = frame.get_dimensions();
        base_position = Point<int16_t>(logical_size.x() / 2, logical_size.y() / 2 + BASE_OFFSET);

        region_maps = {"WorldMap"};
        region_names = {"Maple World"};
        for (nl::node link : nl::nx::map["WorldMap"]["WorldMap.img"]["MapLink"])
        {
            const std::string target = link["link"]["linkMap"];
            if (target.empty() || region_maps.size() >= MAX_REGIONS) continue;
            const std::string name = link["toolTip"];
            region_maps.push_back(target);
            region_names.push_back(name.empty() ? target : name);
        }
        for (size_t tab = 0; tab < MAX_REGIONS; ++tab)
        {
            set_tab_label(tab, tab < region_names.size() ? region_names[tab] : "");
            set_tab_visible(tab, tab < region_names.size());
        }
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
        if (info_spot != selected_spot) build_info();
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

    void UIWorldMap::tab_changed(size_t tab)
    {
        if (!syncing && tab < region_maps.size()) update_world(region_maps[tab]);
    }

    void UIWorldMap::sync_navigation()
    {
        for (const auto& candidate : {current_map, parent_map})
        {
            const auto found = std::find(region_maps.begin(), region_maps.end(), candidate);
            if (found == region_maps.end()) continue;
            syncing = true;
            select_tab(static_cast<size_t>(found - region_maps.begin()));
            syncing = false;
            break;
        }
        region_label.change_text(selected_tab() < region_names.size() ? region_names[selected_tab()] : "");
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

    int UIWorldMap::current_spot() const
    {
        for (size_t i = 0; i < map_spots.size(); ++i)
        {
            const auto& ids = map_spots[i].second.map_ids;
            if (std::find(ids.begin(), ids.end(), mapid) != ids.end()) return static_cast<int>(i);
        }
        return -1;
    }

    int UIWorldMap::spot_at(Point<int16_t> cursorpos) const
    {
        const int64_t reach = px(Constants::touch_first() ? TOUCH_HIT : HIT);
        int nearest = -1;
        int64_t nearest_distance = reach * reach + 1;
        for (size_t i = 0; i < map_spots.size(); ++i)
        {
            const auto center = marker_center(i);
            const int64_t dx = cursorpos.x() - center.x(), dy = cursorpos.y() - center.y();
            if (dx * dx + dy * dy < nearest_distance)
            {
                nearest = static_cast<int>(i);
                nearest_distance = dx * dx + dy * dy;
            }
        }
        return nearest;
    }

    void UIWorldMap::layout_content()
    {
        // The map card and the info pane share the body right of the navigation.
        const auto columns = panes({64, 36});
        const int pad = px(PAD), inset = px(INSET);
        map_card = make_rect(columns[0].l() + pad, columns[0].r() - pad, columns[0].t() + pad, columns[0].b() - pad);
        info_pane = columns[1];
        const auto art = make_rect(map_card.l() + inset, map_card.r() - inset, map_card.t() + inset, map_card.b() - inset);
        scale = std::min(art.width() / static_cast<float>(std::max<int16_t>(1, logical_size.x())),
            art.height() / static_cast<float>(std::max<int16_t>(1, logical_size.y())));
        const auto size = scaled(logical_size);
        origin = Point<int16_t>(art.l() + (art.width() - size.x()) / 2, art.t() + (art.height() - size.y()) / 2);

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
        // The pane's text wraps to its width; rebuild it on the next update.
        info_spot = -2;
    }

    void UIWorldMap::build_info()
    {
        info_spot = selected_spot;
        npcs.clear();
        mobs.clear();
        const int16_t width = std::max<int16_t>(1, info_pane.width() - 2 * px(PAD));
        if (selected_spot < 0 || selected_spot >= static_cast<int>(map_spots.size()))
        {
            info_title.change_text("");
            info_description = Text(Text::A12M, Text::LEFT, Text::WHITE, "Select a map to see what is there.", width);
            return;
        }
        const auto& spot = map_spots[selected_spot].second;
        info_title.change_text(spot.title);
        fit_text(info_title, width);
        info_description = Text(Text::A12M, Text::LEFT, Text::WHITE, spot.description, width);
        if (spot.map_ids.empty()) return;

        // NPCs and monsters placed on the spot's first map, sorted by name.
        std::vector<std::string> npc_names, mob_names;
        for (const auto& [id, life] : NxHelper::Map::get_life_on_map(spot.map_ids.front()))
            (life.first == "n" ? npc_names : mob_names).push_back(life.second);
        for (auto* names : {&npc_names, &mob_names})
        {
            std::sort(names->begin(), names->end());
            auto& lines = names == &npc_names ? npcs : mobs;
            for (const auto& name : *names)
            {
                lines.emplace_back(Text::A12M, Text::LEFT, Text::WHITE, name);
                fit_text(lines.back(), width);
            }
        }
    }

    void UIWorldMap::draw_content(float) const
    {
        // Header region chip.
        const auto header = header_actions();
        const int chip = px(CHIP), chip_top = header.get_vertical().center() - chip / 2;
        if (!region_label.empty())
            draw_chip(make_rect(header.l(), std::min<int>(header.r(), header.l() + chip_width(region_label, true)),
                chip_top, chip_top + chip), region_label, UIIcons::Glyph::WORLD_MAP, true);

        UIStyle::draw_rounded(map_card, UIStyle::CARD_RADIUS, UIStyle::NAV);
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

        // Markers: white rings, ORANGE at the player's map, and an ORANGE ring around the selection.
        const int current = current_spot(), marker = px(MARKER), ring = px(2);
        for (size_t i = 0; i < map_spots.size(); ++i)
        {
            const auto center = marker_center(i);
            UIStyle::draw_circle(around(center, marker), Color::WHITE);
            UIStyle::draw_circle(around(center, marker - 2 * ring),
                static_cast<int>(i) == current ? UIStyle::ORANGE : UIStyle::STEEL);
            if (static_cast<int>(i) == selected_spot)
                UIStyle::draw_ring(around(center, px(SELECTION)), ring, UIStyle::ORANGE);
        }

        // Info pane: name, description, then the NPCs and monsters that fit.
        UIStyle::draw_rounded(info_pane, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(info_pane.l(), info_pane.l() + 1, info_pane.t(), info_pane.b()), 0,
            UIStyle::DIVIDER);
        const int pad = px(PAD), gap = px(GAP), line = px(LINE), band = px(BAND);
        const int left = info_pane.l() + pad, right = info_pane.r() - pad, bottom = info_pane.b() - pad;
        int y = info_pane.t() + pad;
        if (!info_title.empty())
        {
            draw_text_in(info_title, make_rect(left, right, y, y + px(TITLE)), Text::LEFT, UIStyle::TEXT);
            y += px(TITLE) + gap / 2;
        }
        if (!info_description.empty() && y + info_description.height() <= bottom)
        {
            info_description.draw(DrawArgument(Point<int16_t>(static_cast<int16_t>(left), static_cast<int16_t>(y)),
                UIStyle::TEXT_MUTED));
            y += info_description.height() + gap;
        }
        for (const auto* section : {&npcs, &mobs})
        {
            if (section->empty() || y + band > bottom) continue;
            draw_section(make_rect(left, right, y, y + band), section == &npcs ? npc_heading : mob_heading);
            y += band + gap / 2;
            for (const auto& name : *section)
            {
                if (y + line > bottom) break;
                draw_text_in(name, make_rect(left + px(INSET), right, y, y + line), Text::LEFT, UIStyle::TEXT);
                y += line;
            }
            y += gap;
        }
    }

    UIElement::CursorResult UIWorldMap::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        show_path_img = false;
        const int spot = map_card.contains(cursorpos) ? spot_at(cursorpos) : -1;
        if (spot >= 0)
        {
            const auto& nearest = map_spots[spot].second;
            path_img = nearest.path;
            show_path_img = path_img.is_valid();
            if (!down || Constants::touch_first())
                UI::get().show_map(Tooltip::WORLDMAP, nearest.title, nearest.description,
                    nearest.map_ids.empty() ? 0 : nearest.map_ids.front(), nearest.bolded, false);
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && press != marker_press)
            {
                marker_press = press;
                selected_spot = spot;
            }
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
        if (auto link = link_maps.find(id); link != link_maps.end())
        {
            update_world(link->second);
            return Button::IDENTITY;
        }
        return Button::NORMAL;
    }

    void UIWorldMap::update_world(const std::string& world)
    {
        nl::node world_map = nl::nx::map["WorldMap"][world + ".img"];
        current_map = world;
        if (!world_map)
        {
            world_map = nl::nx::map["WorldMap"]["WorldMap.img"];
            current_map = "WorldMap";
        }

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

        map_spots.clear();
        for (nl::node list : world_map["MapList"])
        {
            std::string description = list["desc"];
            std::string title = list["title"];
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
            map_spots.emplace_back(Point<int16_t>(list["spot"]), MapSpot{description, Texture(list["path"]), title,
                bolded, map_ids});
        }
        selected_spot = current_spot();
        info_spot = -2;
        sync_navigation();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }
}
