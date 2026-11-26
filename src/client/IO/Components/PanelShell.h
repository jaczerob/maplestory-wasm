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
#include "UIIcons.h"

#include "../UIWindow.h"

#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Code-drawn button. ROUND: icon cell with the label below. CIRCLE: label inside the circle.
    // TAB: rounded rectangle. PILL: fully rounded ends.
    class PanelButton : public Button
    {
    public:
        enum Shape { ROUND, TAB, CIRCLE, PILL };
        static constexpr int16_t LABEL_HEIGHT = 16;

        explicit PanelButton(Shape shape, const std::string& label = {});

        void draw(Point<int16_t> parentpos) const override;
        Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;
        // Area relative to the parent window.
        void set_area(const Rectangle<int16_t>& area);
        void set_icon(const Texture& icon);
        // Code-drawn icon; replaces the texture icon.
        void set_glyph(UIIcons::Glyph glyph);
        void set_label(const std::string& text);
        void set_selected(bool selected);
        // Disables, or restores a disabled button to NORMAL, keeping hover and press states.
        void set_enabled(bool enabled);
        int16_t label_width() const;
        // Width fitting the label with padding; at least a 44 CSS px target.
        int16_t natural_width() const;

        // Places buttons right to left in a parent-relative row, sized to their labels and
        // shrunk evenly to fit; fill splits the row evenly. Returns the left edge used.
        static int16_t place_row(const std::vector<PanelButton*>& row, const Rectangle<int16_t>& area,
            bool fill = false);

    private:
        Shape shape;
        Text label;
        Texture icon;
        std::optional<UIIcons::Glyph> glyph;
        Rectangle<int16_t> area;
        bool selected = false;
    };

    // Fixed full-height panel with title, optional tabs, close button, and content area.
    // Opening a panel closes the open one. Contract: docs/ui-windows.md#panel-shell.
    class UIPanel : public UIWindow
    {
    public:
        ~UIPanel() override;

        void draw(float alpha) const final;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void toggle_active() override;

    protected:
        explicit UIPanel(const std::string& title, const std::vector<std::string>& tabs = {});

        // Deactivates the panel; override to discard drafts, then call UIPanel::close.
        virtual void close();
        // Screen rectangle below the title and tabs.
        Rectangle<int16_t> content() const;
        // Content split into two views: side by side, or stacked when either would be narrower than min_width.
        std::array<Rectangle<int16_t>, 2> paired_content(int16_t min_width) const;
        size_t selected_tab() const;
        void select_tab(size_t tab);
        // Screen rectangle of a tab; empty when hidden or out of range.
        Rectangle<int16_t> tab_bounds(size_t tab) const;
        // Hidden tabs leave the strip and the rest reflow; disabled tabs show but ignore presses.
        void set_tab_visible(size_t tab, bool visible);
        void set_tab_enabled(size_t tab, bool enabled);
        // Places the PanelButton buttons[id] at a screen rectangle.
        void place_button(uint16_t id, const Rectangle<int16_t>& screen);
        // Activates the panel and closes the open one.
        void open();

        // Reads NX art once, from the first update on the main loop.
        virtual void load_art() {}
        // Places content after the panel moves or resizes.
        virtual void layout_content() {}
        virtual void draw_content(float alpha) const {}
        virtual void tab_changed(size_t tab) {}

        // Adopters delegate unhandled input here so the close button and tabs work.
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

    private:
        void claim();
        PanelButton* tab_button(size_t tab) const;

        Text title;
        // The close button, then one button per tab.
        std::vector<std::unique_ptr<PanelButton>> chrome;
        Rectangle<int16_t> content_area;
        size_t tab = 0;
        uint64_t chrome_press = 0;
        bool art_loaded = false;
    };
}
