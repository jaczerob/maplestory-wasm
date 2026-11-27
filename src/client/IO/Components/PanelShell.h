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
    // Typography roles (Revision 3): A13B labels drawn with a glyph box this many CSS px tall.
    namespace TypeRole
    {
        inline constexpr double TITLE = 17, NAV = 12, BUTTON = 12, TAB = 12;

        // Draw scale giving text the role's glyph box height; 1 while its font is unmeasured.
        float scale(const Text& text, double role);
        // Draws text at the role's size, shrunk to fit rect, centred vertically and aligned in it.
        void draw(const Text& text, const Rectangle<int16_t>& rect, double role, Text::Alignment align,
            const Color& tint = Color::WHITE);
        // As draw, with a glyph box of box UI pixels.
        void draw_box(const Text& text, const Rectangle<int16_t>& rect, float box, Text::Alignment align,
            const Color& tint = Color::WHITE);
    }

    // Code-drawn control. BUTTON: filled button in a variant. ROUND: STEEL circle with a glyph or icon and an
    // optional label below. TAB: underline tab. NAV: left navigation row. TOGGLE: switch, on while selected.
    // GLYPH: bare white glyph, such as Close. Specs: docs/mobile-ui/unified-ui.md#components.
    class PanelButton : public Button
    {
    public:
        enum Shape { BUTTON, ROUND, TAB, NAV, TOGGLE, GLYPH };
        enum Variant { PRIMARY, SECONDARY, TERTIARY };
        static constexpr int16_t LABEL_HEIGHT = 16;

        explicit PanelButton(Shape shape, const std::string& label = {}, Variant variant = PRIMARY);

        void draw(Point<int16_t> parentpos) const override;
        Rectangle<int16_t> bounds(Point<int16_t> parentpos) const override;
        // Area relative to the parent window.
        void set_area(const Rectangle<int16_t>& area);
        void set_icon(const Texture& icon);
        // Code-drawn icon; replaces the texture icon.
        void set_glyph(UIIcons::Glyph glyph);
        void set_label(const std::string& text);
        // BUTTON: the label's glyph box in UI pixels; 0 keeps the Button role's size.
        void set_label_box(float box) { label_box = box; }
        // TAB: a count after the label. NAV: a line above the label, such as a locked row's unlock level.
        void set_caption(const std::string& text);
        void set_variant(Variant variant);
        void set_selected(bool selected);
        bool is_selected() const;
        // Disables, or restores a disabled button to NORMAL, keeping hover and press states.
        void set_enabled(bool enabled);
        // Label width as drawn, at its typography role's size.
        int16_t label_width() const;
        // Width fitting the label with padding; at least a 44 CSS px target (96 for BUTTON).
        int16_t natural_width() const;

        // Places buttons right to left in a parent-relative row, sized to their labels and
        // shrunk evenly to fit; fill splits the row evenly. Returns the left edge used.
        static int16_t place_row(const std::vector<PanelButton*>& row, const Rectangle<int16_t>& area,
            bool fill = false);

    private:
        Color state_fill(const Color& base) const;
        double role() const;
        void draw_button(const Rectangle<int16_t>& box) const;
        void draw_round(const Rectangle<int16_t>& box) const;
        void draw_tab(const Rectangle<int16_t>& box) const;
        void draw_nav(const Rectangle<int16_t>& box) const;
        void draw_toggle(const Rectangle<int16_t>& box) const;

        Shape shape;
        Variant variant;
        Text label;
        Text caption;
        Texture icon;
        std::optional<UIIcons::Glyph> glyph;
        Rectangle<int16_t> area;
        bool selected = false;
        float label_box = 0;
    };

    // Window frame rectangles in UI pixels: a card holding a header with the title and Close, optional left
    // navigation, an optional underline tab strip, and the body below them.
    struct PanelFrame
    {
        Rectangle<int16_t> card, header, title, close, nav, tabs, body;
        int16_t nav_row = 0;

        // The card is centred in usable, or fills it when card is false; ui_per_css converts CSS pixels to UI pixels.
        static PanelFrame compute(const Rectangle<int16_t>& usable, double ui_per_css, bool nav, bool tabs,
            bool touch, bool card = true);
    };

    // Window card over a BACKDROP dim: frame, tabs (an underline strip or left navigation rows), and content.
    // Presses on the backdrop are claimed and close nothing. Opening a panel closes the open one.
    // Contract: docs/ui-windows.md#panel-shell.
    class UIPanel : public UIWindow
    {
    public:
        enum TabStyle { UNDERLINE, NAVIGATION };

        ~UIPanel() override;

        void draw(float alpha) const final;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void toggle_active() override;

    protected:
        explicit UIPanel(const std::string& title, const std::vector<std::string>& tabs = {},
            TabStyle style = UNDERLINE);

        // Deactivates the panel; override to discard drafts, then call UIPanel::close.
        virtual void close();
        // Screen rectangle below the header and tabs, right of the navigation, edge to edge.
        Rectangle<int16_t> body() const;
        // The body inset by the content padding.
        Rectangle<int16_t> content() const;
        // The body split into columns at the given percentages of its width; the last takes the remainder.
        std::vector<Rectangle<int16_t>> panes(const std::vector<int>& percents) const;
        // Header strip between the title and Close, for right-aligned header actions (see place_row).
        Rectangle<int16_t> header_actions() const;
        // Content split into two views: side by side, or stacked when either would be narrower than min_width.
        std::array<Rectangle<int16_t>, 2> paired_content(int16_t min_width) const;
        size_t selected_tab() const;
        void select_tab(size_t tab);
        // Screen rectangle of a tab; empty when hidden, scrolled out of the navigation, or out of range.
        Rectangle<int16_t> tab_bounds(size_t tab) const;
        // Hidden tabs leave the strip and the rest reflow. Disabled tabs show (navigation rows as locked)
        // but ignore presses.
        void set_tab_visible(size_t tab, bool visible);
        void set_tab_enabled(size_t tab, bool enabled);
        void set_tab_caption(size_t tab, const std::string& caption);
        void set_tab_label(size_t tab, const std::string& label);
        // Places the PanelButton buttons[id] at a screen rectangle.
        void place_button(uint16_t id, const Rectangle<int16_t>& screen);
        // Activates the panel and closes the open one.
        void open();

        // Reads NX art once, from the first update on the main loop.
        virtual void load_art() {}
        // Places content after the panel moves or resizes.
        virtual void layout_content() {}
        virtual void draw_content(float alpha) const {}
        // Backdrop, card, header, title, navigation, and tab strip; a panel with its own frame draws it here.
        virtual void draw_frame() const;
        // False lays the frame over the whole usable rect, for a panel that draws its own (the menu drawer).
        virtual bool centred_card() const { return true; }
        virtual void tab_changed(size_t tab) {}

        // Adopters delegate unhandled input here so Close, the tabs, and the navigation chevrons work.
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

    private:
        // Chrome order: Close, the navigation chevrons, then one button per tab.
        enum Chrome : size_t { CLOSE, NAV_UP, NAV_DOWN, FIRST_TAB };

        void claim();
        void layout_tabs();
        void scroll_nav(int rows);
        PanelButton* tab_button(size_t tab) const;
        Rectangle<int16_t> relative(const Rectangle<int16_t>& screen) const;

        Text title;
        TabStyle style;
        std::string full_title;
        std::vector<std::unique_ptr<PanelButton>> chrome;
        PanelFrame frame;
        Rectangle<int16_t> content_area;
        size_t tab = 0;
        size_t nav_first = 0;
        uint64_t chrome_press = 0;
        bool art_loaded = false;
    };

    // Centred modal card over a BACKDROP: header with a centred title and Close, body, and a footer row.
    struct DialogFrame
    {
        Rectangle<int16_t> card, header, close, body, footer;

        // body_height is clamped so the card fits usable.
        static DialogFrame compute(const Rectangle<int16_t>& usable, double ui_per_css, int16_t body_height,
            bool touch);
        // Backdrop over screen (pass Constants::screen_ui()), card, header, and title. Owners draw Close and the buttons.
        void draw(const Rectangle<int16_t>& screen, const Text& title) const;
        // Centres primary, with secondary (optional) on its left, in the footer, at areas relative to parent.
        void place_buttons(PanelButton& primary, PanelButton* secondary, Point<int16_t> parent) const;
    };
}
