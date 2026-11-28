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
#include "Template/Rectangle.h"

#include <cstdint>
#include <algorithm>
#include <cmath>
#include <utility>

namespace jrc
{
    namespace Constants
    {
        // Timestep, e.g. the granularity in which the game advances.
        constexpr uint16_t TIMESTEP = 8;
        // Window and screen width.
        constexpr int16_t VIEWWIDTH = 800;
        // Window and screen height.
        constexpr int16_t VIEWHEIGHT = 600;
        // View y offset.
        constexpr int16_t VIEWYOFFSET = 10;

        inline int16_t runtime_view_width = VIEWWIDTH;
        inline int16_t runtime_view_height = VIEWHEIGHT;
        inline int16_t runtime_world_width = VIEWWIDTH;
        inline int16_t runtime_world_height = VIEWHEIGHT;
        inline uint32_t runtime_framebuffer_width = VIEWWIDTH;
        inline uint32_t runtime_framebuffer_height = VIEWHEIGHT;
        inline double runtime_css_width = VIEWWIDTH;
        inline double runtime_css_height = VIEWHEIGHT;
        inline double runtime_density = 1.0;
        inline double runtime_ui_scale = 1.0;
        inline double runtime_world_scale = 1.0;
        inline Rectangle<int16_t> runtime_usable_ui{0, VIEWWIDTH, 0, VIEWHEIGHT};
        inline Rectangle<double> runtime_usable_css{0, VIEWWIDTH, 0, VIEWHEIGHT};
        inline Rectangle<double> runtime_layout_css{0, VIEWWIDTH, 0, VIEWHEIGHT};
        inline Rectangle<int16_t> runtime_layout_ui{0, VIEWWIDTH, 0, VIEWHEIGHT};
        inline uint32_t runtime_viewport_revision = 0;
        inline bool runtime_touch_first = false;
        inline bool runtime_portrait_blocked = false;
        inline bool runtime_fit_shop = false;
        inline bool runtime_zoom_game = false;
        // CSS pixels per layout CSS pixel; above 1 only while the game UI zooms.
        inline double runtime_ui_zoom = 1.0;
        inline bool runtime_editor_open = false;

        inline int16_t viewwidth()
        {
            return runtime_view_width;
        }

        inline int16_t viewheight()
        {
            return runtime_view_height;
        }

        inline void set_viewsize(int32_t width, int32_t height)
        {
            if (width > 0) runtime_view_width = runtime_world_width = static_cast<int16_t>(std::min(width, 32767));
            if (height > 0) runtime_view_height = runtime_world_height = static_cast<int16_t>(std::min(height, 32767));
            runtime_ui_scale = runtime_world_scale = runtime_density = 1.0;
            runtime_framebuffer_width = width > 0 ? static_cast<uint32_t>(std::min(width, 32767)) : runtime_framebuffer_width;
            runtime_framebuffer_height = height > 0 ? static_cast<uint32_t>(std::min(height, 32767)) : runtime_framebuffer_height;
            if (width > 0) runtime_css_width = std::min(width, 32767);
            if (height > 0) runtime_css_height = std::min(height, 32767);
            runtime_usable_ui = runtime_layout_ui = {0, runtime_view_width, 0, runtime_view_height};
            runtime_usable_css = {0, runtime_css_width, 0, runtime_css_height};
            runtime_layout_css = runtime_usable_css;
            runtime_touch_first = runtime_portrait_blocked = false;
            runtime_fit_shop = runtime_zoom_game = runtime_editor_open = false;
            runtime_ui_zoom = 1.0;
            ++runtime_viewport_revision;
        }

        inline int16_t worldwidth() { return runtime_world_width; }
        inline int16_t worldheight() { return runtime_world_height; }
        inline uint32_t framebufferwidth() { return runtime_framebuffer_width; }
        inline uint32_t framebufferheight() { return runtime_framebuffer_height; }
        inline double csswidth() { return runtime_css_width; }
        inline double cssheight() { return runtime_css_height; }
        inline double density() { return runtime_density; }
        inline double uiscale() { return runtime_ui_scale; }
        inline double worldscale() { return runtime_world_scale; }
        inline const Rectangle<int16_t>& usable_ui() { return runtime_usable_ui; }
        // usable_ui without the on-screen keyboard: as of the last update with no browser editor open.
        inline const Rectangle<int16_t>& layout_ui() { return runtime_layout_ui; }
        // Whether an open browser editor's on-screen keyboard covers the bottom of layout_ui.
        inline bool keyboard_open() { return runtime_editor_open && runtime_usable_ui.b() < runtime_layout_ui.b(); }
        // The whole canvas in UI pixels; UI y = 0 sits VIEWYOFFSET below the canvas top.
        inline Rectangle<int16_t> screen_ui()
        {
            return {0, runtime_view_width, static_cast<int16_t>(-VIEWYOFFSET),
                static_cast<int16_t>(runtime_view_height - VIEWYOFFSET)};
        }
        inline uint32_t viewport_revision() { return runtime_viewport_revision; }
        inline bool touch_first() { return runtime_touch_first; }
        inline bool portrait_blocked() { return runtime_portrait_blocked; }

        // In-game zoom: the UI lays out as if the CSS viewport were at most 640 x 360.
        inline double ui_zoom_for(double width, double height)
        {
            return std::max(1.0, std::min(width / 640, height / 360));
        }

        // UI scale for a CSS viewport laid out at 1 / zoom of its size.
        inline double ui_scale_for(double width, double height, double zoom = 1.0)
        {
            return zoom * std::clamp(std::min(width / zoom / VIEWWIDTH, height / zoom / VIEWHEIGHT), 0.8, 1.5);
        }

        inline double ui_zoom() { return runtime_ui_zoom; }

        // UI pixels per CSS pixel of a layout metric; grows with the in-game zoom.
        inline double ui_per_css()
        {
            return viewwidth() * runtime_ui_zoom / csswidth();
        }

        inline int16_t ui_pixels(double css_pixels)
        {
            return static_cast<int16_t>(std::ceil(css_pixels * ui_per_css()));
        }

        // Desktop draws the HUD smaller than its touch metrics; touch keeps 44 px targets.
        constexpr double DESKTOP_HUD_SCALE = 0.8;

        inline double hud_scale() { return touch_first() ? 1.0 : DESKTOP_HUD_SCALE; }

        // UI pixels of a HUD metric given in CSS pixels.
        inline int16_t hud_pixels(double css_pixels) { return ui_pixels(css_pixels * hud_scale()); }

        // Draw scale that keeps CSS-sized art, such as the cursor, at its unzoomed on-screen size.
        inline double unzoomed_scale()
        {
            return runtime_ui_zoom > 1.0 ? ui_scale_for(csswidth(), cssheight()) / uiscale() : 1.0;
        }

        inline std::pair<int16_t, int16_t> ui_pointer(double x, double y, bool backing_pixels)
        {
            if (!std::isfinite(x) || !std::isfinite(y)) return {};
            double width = backing_pixels ? runtime_framebuffer_width : runtime_css_width;
            double height = backing_pixels ? runtime_framebuffer_height : runtime_css_height;
            x = x / width * runtime_view_width;
            y = y / height * runtime_view_height - VIEWYOFFSET;
            return {static_cast<int16_t>(std::lround(std::clamp(x, -32768.0, 32767.0))),
                static_cast<int16_t>(std::lround(std::clamp(y, -32768.0, 32767.0)))};
        }

        inline std::pair<int16_t, int16_t> world_pointer(int16_t x, int16_t y)
        {
            double world_x = static_cast<double>(x) * runtime_world_width / runtime_view_width;
            double world_y = (static_cast<double>(y) + VIEWYOFFSET) * runtime_world_height / runtime_view_height - VIEWYOFFSET;
            return {static_cast<int16_t>(std::lround(std::clamp(world_x, -32768.0, 32767.0))),
                static_cast<int16_t>(std::lround(std::clamp(world_y, -32768.0, 32767.0)))};
        }

        inline std::pair<int32_t, int32_t> displayed_pointer(double x, double y, bool backing_pixels)
        {
            if (!std::isfinite(x) || !std::isfinite(y)) return {};
            if (backing_pixels)
            {
                x = x / runtime_framebuffer_width * runtime_css_width;
                y = y / runtime_framebuffer_height * runtime_css_height;
            }
            return {static_cast<int32_t>(std::lround(std::clamp(x, 0.0, 2147483647.0))),
                static_cast<int32_t>(std::lround(std::clamp(y, 0.0, 2147483647.0)))};
        }

        inline void set_viewport_metrics(double css_width, double css_height, double device_density,
            double framebuffer_width = 0.0, double framebuffer_height = 0.0)
        {
            if (!std::isfinite(css_width) || !std::isfinite(css_height) ||
                !std::isfinite(device_density) || !std::isfinite(framebuffer_width) ||
                !std::isfinite(framebuffer_height) || css_width <= 0 || css_height <= 0 ||
                css_width > 65534 || css_height > 65534 || device_density <= 0 ||
                framebuffer_width > 2147483647.0 || framebuffer_height > 2147483647.0)
            {
                return;
            }
            double world_scale = std::min({2.0, css_width / VIEWWIDTH, css_height / VIEWHEIGHT});
            const double zoom = runtime_zoom_game ? ui_zoom_for(css_width, css_height) : 1.0;
            double ui_scale = ui_scale_for(css_width, css_height, zoom);
            if (world_scale <= 0 || ui_scale <= 0) return;
            if (css_width / world_scale > 32767 || css_height / world_scale > 32767 ||
                css_width / ui_scale > 32767 || css_height / ui_scale > 32767) return;
            double density = std::min(device_density, 2.0);
            constexpr double MAX_FRAMEBUFFER_PIXELS = 8294400.0;
            density = std::min(density, std::sqrt(MAX_FRAMEBUFFER_PIXELS / (css_width * css_height)));
            while (std::round(css_width * density) * std::round(css_height * density) > MAX_FRAMEBUFFER_PIXELS)
                density -= 1.0 / std::max(css_width, css_height);
            if (density <= 0 || !std::isfinite(density)) return;
            runtime_world_scale = world_scale;
            runtime_ui_scale = ui_scale;
            runtime_ui_zoom = zoom;
            runtime_world_width = static_cast<int16_t>(std::lround(css_width / world_scale));
            runtime_world_height = static_cast<int16_t>(std::lround(css_height / world_scale));
            runtime_view_width = static_cast<int16_t>(std::lround(css_width / ui_scale));
            runtime_view_height = static_cast<int16_t>(std::lround(css_height / ui_scale));
            runtime_density = density;
            const bool resized = runtime_css_width != css_width || runtime_css_height != css_height;
            if (resized) runtime_layout_css = {0, css_width, 0, css_height};
            runtime_css_width = css_width;
            runtime_css_height = css_height;
            runtime_framebuffer_width = static_cast<uint32_t>(std::clamp(std::round(framebuffer_width > 0 ? framebuffer_width : css_width * density), 1.0, 2147483647.0));
            runtime_framebuffer_height = static_cast<uint32_t>(std::clamp(std::round(framebuffer_height > 0 ? framebuffer_height : css_height * density), 1.0, 2147483647.0));
            runtime_usable_ui = {0, viewwidth(), 0, viewheight()};
            if (resized) runtime_layout_ui = runtime_usable_ui;
            runtime_usable_css = {0, css_width, 0, css_height};
            ++runtime_viewport_revision;
        }

        inline void set_usable_ui(double left, double top, double right, double bottom, bool touch, bool portrait,
            bool editor_open = false)
        {
            if (!std::isfinite(left) || !std::isfinite(top) || !std::isfinite(right) || !std::isfinite(bottom) ||
                left >= right || top >= bottom) return;
            runtime_usable_css = {left, right, top, bottom};
            runtime_editor_open = editor_open;
            if (!editor_open) runtime_layout_css = runtime_usable_css;
            const double zoom = runtime_zoom_game ? ui_zoom_for(csswidth(), cssheight()) : 1.0;
            const double normal_scale = ui_scale_for(csswidth(), cssheight(), zoom);
            const double fitting_scale = std::min({normal_scale, runtime_layout_css.width() / VIEWWIDTH,
                runtime_layout_css.height() / (VIEWHEIGHT + VIEWYOFFSET)});
            const double scale = runtime_fit_shop ? fitting_scale : normal_scale;
            if (csswidth() / scale <= 32767 && cssheight() / scale <= 32767)
            {
                runtime_ui_scale = scale;
                runtime_ui_zoom = runtime_fit_shop ? 1.0 : zoom;
                runtime_view_width = static_cast<int16_t>(std::lround(csswidth() / scale));
                runtime_view_height = static_cast<int16_t>(std::lround(cssheight() / scale));
            }
            const auto to_ui = [touch](const Rectangle<double>& css, Rectangle<int16_t>& ui) {
                const auto [l, t] = ui_pointer(css.l(), css.t(), false);
                const auto [r, b] = ui_pointer(css.r(), css.b(), false);
                // The canvas top is UI y = -VIEWYOFFSET: touch keeps it, desktop starts at 0.
                const auto usable_top = touch ? t : std::max<int16_t>(0, t);
                if (l < r && usable_top < b) ui = {l, r, usable_top, b};
            };
            to_ui(runtime_usable_css, runtime_usable_ui);
            to_ui(runtime_layout_css, runtime_layout_ui);
            runtime_touch_first = touch;
            runtime_portrait_blocked = touch && portrait;
            ++runtime_viewport_revision;
        }

        inline void reapply_usable_ui()
        {
            const auto bounds = runtime_usable_css;
            set_usable_ui(bounds.l(), bounds.t(), bounds.r(), bounds.b(), touch_first(), portrait_blocked(), runtime_editor_open);
        }

        inline bool fit_shop_ui(bool fit)
        {
            if (fit == runtime_fit_shop) return false;
            runtime_fit_shop = fit;
            reapply_usable_ui();
            return true;
        }

        // Turns the in-game zoom (ui_zoom_for) on or off; returns whether it changed.
        inline bool zoom_game_ui(bool zoom)
        {
            if (zoom == runtime_zoom_game) return false;
            runtime_zoom_game = zoom;
            reapply_usable_ui();
            return true;
        }
    }
}
