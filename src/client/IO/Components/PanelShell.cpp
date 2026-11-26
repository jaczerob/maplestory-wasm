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
#include "PanelShell.h"

#include "UIStyle.h"
#include "UnifiedHudLayout.h"

#include "../UI.h"
#include "../../Audio/Audio.h"
#include "../../Constants.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double MAX_WIDTH = 640;
        constexpr double PADDING = 8;
        constexpr double TARGET = 44;
        constexpr double TAB_WIDTH = 160;
        constexpr double TAB_GAP = 4;

        UIPanel* open_panel = nullptr;

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    PanelButton::PanelButton(Shape button_shape, const std::string& text)
        : shape(button_shape), label(Text::A11M, Text::CENTER, Text::WHITE, text)
    {
        state = NORMAL;
        active = true;
    }

    void PanelButton::draw(Point<int16_t> parentpos) const
    {
        if (!active) return;
        const auto box = bounds(parentpos);
        const bool lit = selected || state == MOUSEOVER || state == PRESSED;
        const Color& edge = lit ? UIStyle::ACCENT : UIStyle::PANEL_BORDER;
        auto face = box;
        if (shape == ROUND)
        {
            const int16_t size = std::min<int16_t>(box.width(),
                static_cast<int16_t>(box.height() - (label.empty() ? 0 : LABEL_HEIGHT)));
            const auto left = static_cast<int16_t>(box.l() + (box.width() - size) / 2);
            face = {left, static_cast<int16_t>(left + size), box.t(), static_cast<int16_t>(box.t() + size)};
            UIStyle::draw_circle(face, UIStyle::CELL);
            UIStyle::draw_ring(face, lit ? 2 : UIStyle::BORDER, edge);
        }
        else
            UIStyle::draw_panel(face, UIStyle::CELL_RADIUS, UIStyle::CELL, edge);

        if (icon.is_valid() && face.width() > 0)
        {
            // Fit the art into the inner 60% of the face, at most doubled.
            const auto native = icon.get_dimensions();
            const float inner = face.width() * 0.6f;
            const float scale = std::min({inner / native.x(), inner / native.y(), 2.0f});
            const Point<int16_t> size(static_cast<int16_t>(native.x() * scale), static_cast<int16_t>(native.y() * scale));
            const Point<int16_t> center(face.get_horizontal().center(), face.get_vertical().center());
            icon.draw(DrawArgument(center - size / 2 + icon.get_origin(), size));
        }
        if (state == PRESSED || state == DISABLED)
        {
            if (shape == ROUND) UIStyle::draw_circle(face, UIStyle::COOLDOWN);
            else UIStyle::draw_panel(face, UIStyle::CELL_RADIUS, UIStyle::COOLDOWN, UIStyle::COOLDOWN);
        }

        if (!label.empty())
            label.draw({box.get_horizontal().center(), static_cast<int16_t>(shape == ROUND ? face.b() + 2 :
                box.get_vertical().center() - label.height() / 2)});
        if (shape == TAB && selected)
            UIStyle::draw_panel({static_cast<int16_t>(face.l() + UIStyle::CELL_RADIUS),
                static_cast<int16_t>(face.r() - UIStyle::CELL_RADIUS), static_cast<int16_t>(face.b() - 3),
                static_cast<int16_t>(face.b() - 1)}, 1, UIStyle::ACCENT, UIStyle::ACCENT);
    }

    Rectangle<int16_t> PanelButton::bounds(Point<int16_t> parentpos) const
    {
        return {area.getlt() + parentpos, area.getrb() + parentpos};
    }

    void PanelButton::set_area(const Rectangle<int16_t>& new_area)
    {
        area = new_area;
    }

    void PanelButton::set_icon(const Texture& new_icon)
    {
        icon = new_icon;
    }

    void PanelButton::set_selected(bool value)
    {
        selected = value;
        label.change_color(selected ? Text::YELLOW : Text::WHITE);
    }

    int16_t PanelButton::label_width() const
    {
        return label.width();
    }

    UIPanel::UIPanel(const std::string& title_text, const std::vector<std::string>& tabs)
        : UIWindow({0, 0}), title(Text::A13B, Text::LEFT, Text::WHITE, title_text)
    {
        chrome.push_back(std::make_unique<PanelButton>(PanelButton::ROUND));
        for (const auto& label : tabs)
            chrome.push_back(std::make_unique<PanelButton>(PanelButton::TAB, label));
        if (chrome.size() > 1) chrome[1]->set_selected(true);
        claim();
    }

    UIPanel::~UIPanel()
    {
        if (open_panel == this) open_panel = nullptr;
    }

    void UIPanel::claim()
    {
        if (open_panel && open_panel != this && open_panel->is_active())
            open_panel->close();
        open_panel = this;
    }

    void UIPanel::close()
    {
        deactivate();
    }

    void UIPanel::toggle_active()
    {
        UIWindow::toggle_active();
        if (active) claim();
    }

    void UIPanel::draw(float alpha) const
    {
        UIStyle::draw_panel(get_bounds(), UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        const int16_t header = px(TARGET) + px(PADDING);
        title.draw({static_cast<int16_t>(position.x() + px(PADDING)),
            static_cast<int16_t>(position.y() + (header - title.height()) / 2)});
        for (const auto& control : chrome)
            control->draw(position);
        draw_content(alpha);
        UIWindow::draw(alpha);
    }

    void UIPanel::update()
    {
        if (!art_loaded)
        {
            art_loaded = true;
            chrome.front()->set_icon(Texture(nl::nx::ui["Basic.img"]["BtClose"]["normal"]["0"]));
            load_art();
        }
        UIWindow::update();
    }

    void UIPanel::update_screen(int16_t, int16_t)
    {
        const auto area = UnifiedHudLayout::current().panel;
        const auto width = std::min<int16_t>(area.width(), px(MAX_WIDTH));
        position = {static_cast<int16_t>(area.l() + (area.width() - width) / 2), area.t()};
        dimension = {width, area.height()};

        const int16_t pad = px(PADDING), target = px(TARGET), half = pad / 2;
        chrome.front()->set_area({static_cast<int16_t>(width - half - target), static_cast<int16_t>(width - half),
            half, static_cast<int16_t>(half + target)});
        int16_t top = target + pad;
        if (const auto tabs = static_cast<int16_t>(chrome.size() - 1); tabs > 0)
        {
            const int16_t gap = px(TAB_GAP);
            const auto tab_width = std::min<int16_t>(px(TAB_WIDTH), (width - 2 * pad - (tabs - 1) * gap) / tabs);
            for (int16_t i = 0; i < tabs; ++i)
            {
                const auto left = static_cast<int16_t>(pad + i * (tab_width + gap));
                chrome[i + 1]->set_area({left, static_cast<int16_t>(left + tab_width), top,
                    static_cast<int16_t>(top + target)});
            }
            top += target + pad;
        }
        content_area = {static_cast<int16_t>(position.x() + pad), static_cast<int16_t>(position.x() + width - pad),
            static_cast<int16_t>(position.y() + top),
            static_cast<int16_t>(position.y() + std::max<int16_t>(top, dimension.y() - pad))};
        layout_content();
    }

    void UIPanel::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape && active) close();
    }

    Rectangle<int16_t> UIPanel::content() const
    {
        return content_area;
    }

    size_t UIPanel::selected_tab() const
    {
        return tab;
    }

    void UIPanel::select_tab(size_t index)
    {
        if (index == tab || index + 1 >= chrome.size()) return;
        chrome[tab + 1]->set_selected(false);
        tab = index;
        chrome[tab + 1]->set_selected(true);
        tab_changed(tab);
    }

    UIElement::CursorResult UIPanel::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        PanelButton* hit = nullptr;
        size_t index = 0;
        for (size_t i = 0; i < chrome.size(); ++i)
        {
            auto& control = *chrome[i];
            const bool over = control.bounds(position).contains(cursorpos);
            if (over)
            {
                hit = &control;
                index = i;
            }
            if (!down || control.get_state() != Button::PRESSED)
                control.set_state(over ? Button::MOUSEOVER : Button::NORMAL);
        }
        if (!hit) return UIWindow::send_window_cursor(down, cursorpos);

        const uint64_t press = UI::get().get_cursor_press_id();
        if (down && chrome_press != press)
        {
            chrome_press = press;
            hit->set_state(Button::PRESSED);
            Sound(Sound::BUTTONCLICK).play();
            if (index == 0) close();
            else select_tab(index - 1);
            return {Cursor::CLICKING, true};
        }
        return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIPanel::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        for (auto& control : chrome)
            if (control->get_state() == Button::MOUSEOVER || (!down && control->get_state() == Button::PRESSED))
                control->set_state(Button::NORMAL);
        return UIWindow::remove_window_cursor(down, cursorpos);
    }
}
