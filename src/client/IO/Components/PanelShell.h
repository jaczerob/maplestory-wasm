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
#include "../UIWindow.h"

#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"

#include <memory>
#include <string>
#include <vector>

namespace jrc
{
    // Code-drawn button: a round icon cell with its label below, or a rounded tab.
    class PanelButton : public Button
    {
    public:
        enum Shape { ROUND, TAB };
        static constexpr int16_t LABEL_HEIGHT = 16;

        explicit PanelButton(Shape shape, const std::string& label = {});

        void draw(Point<int16_t> parentpos) const override;
        Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;
        // Area relative to the parent window.
        void set_area(const Rectangle<int16_t>& area);
        void set_icon(const Texture& icon);
        void set_selected(bool selected);
        int16_t label_width() const;

    private:
        Shape shape;
        Text label;
        Texture icon;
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
        size_t selected_tab() const;
        void select_tab(size_t tab);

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

        Text title;
        // The close button, then one button per tab.
        std::vector<std::unique_ptr<PanelButton>> chrome;
        Rectangle<int16_t> content_area;
        size_t tab = 0;
        uint64_t chrome_press = 0;
        bool art_loaded = false;
    };
}
