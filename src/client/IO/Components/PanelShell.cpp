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

#include "TextFit.h"
#include "UIStyle.h"

#include "../UI.h"
#include "../../Audio/Audio.h"
#include "../../Constants.h"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double PADDING = 12;
        constexpr double LABEL_PADDING = 16;
        constexpr double BUTTON_HEIGHT = 34;
        constexpr double MIN_BUTTON = 96;
        constexpr double EDGE = 2;
        constexpr double ROUND_DIAMETER = 28;
        constexpr int ROUND_GLYPH_PERCENT = 55;
        constexpr double CLOSE_GLYPH = 20;
        constexpr double TOGGLE_WIDTH = 52;
        constexpr double TOGGLE_HEIGHT = 28;
        constexpr double KNOB_INSET = 3;
        constexpr double UNDERLINE = 3;
        constexpr double UNDERLINE_INSET = 8;
        constexpr double LOCK = 15;
        constexpr double CHEVRON = 32;
        constexpr double DIALOG_WIDTH = 720;
        constexpr double DIALOG_HEADER = 56;
        constexpr Color TOGGLE_OFF{0xA0A4AAFFu};

        UIPanel* open_panel = nullptr;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // width x height centred in box, clamped to it.
        Rect centered(const Rect& box, int width, int height)
        {
            width = std::min<int>(width, box.width());
            height = std::min<int>(height, box.height());
            const int l = box.l() + (box.width() - width) / 2, t = box.t() + (box.height() - height) / 2;
            return make_rect(l, l + width, t, t + height);
        }

        // Button face height: 34 CSS px, 44 on touch.
        int16_t button_height()
        {
            return px(Constants::touch_first() ? TARGET : BUTTON_HEIGHT);
        }
    }

    float TypeRole::scale(const Text& text, double role)
    {
        const auto font = text.metrics();
        const int glyphs = font.ascent + font.descent;
        return glyphs > 0 ? px(role) / static_cast<float>(glyphs) : 1;
    }

    void TypeRole::draw(const Text& text, const Rect& rect, double role, Text::Alignment align, const Color& tint)
    {
        draw_box(text, rect, px(role), align, tint);
    }

    void TypeRole::draw_box(const Text& text, const Rect& rect, float box, Text::Alignment align, const Color& tint)
    {
        if (text.empty()) return;
        const auto font = text.metrics();
        const int glyphs = font.ascent + font.descent;
        // Unmeasured glyphs (fonts not loaded) draw at the font's own size.
        if (glyphs <= 0 || text.width() <= 0) return draw_text_in(text, rect, align, tint);
        draw_text_scaled_in(text, rect, tint, std::min(box / glyphs, text_fit_scale(text, rect)), align);
    }

    PanelButton::PanelButton(Shape button_shape, const std::string& text, Variant button_variant)
        : shape(button_shape), variant(button_variant),
          label(button_shape == ROUND ? Text::A11M : Text::A13B, Text::LEFT, Text::WHITE, text),
          caption(Text::A11M, Text::LEFT, Text::WHITE)
    {
        state = NORMAL;
        active = true;
    }

    Color PanelButton::state_fill(const Color& base) const
    {
        return state == MOUSEOVER ? UIStyle::shade(base, 0.06f) : state == PRESSED ? UIStyle::shade(base, -0.10f) : base;
    }

    double PanelButton::role() const
    {
        return shape == TAB ? TypeRole::TAB : shape == NAV ? TypeRole::NAV : TypeRole::BUTTON;
    }

    void PanelButton::draw(Point<int16_t> parentpos) const
    {
        if (!active || area.width() <= 0 || area.height() <= 0) return;
        const auto box = bounds(parentpos);
        switch (shape)
        {
        case BUTTON: draw_button(box); break;
        case ROUND: draw_round(box); break;
        case TAB: draw_tab(box); break;
        case NAV: draw_nav(box); break;
        case TOGGLE: draw_toggle(box); break;
        case GLYPH:
            if (glyph)
                UIIcons::draw_glyph_in(*glyph, UIIcons::centered_square(box, px(CLOSE_GLYPH)),
                    state == DISABLED ? UIStyle::TEXT_MUTED : state_fill(Color::WHITE));
            break;
        }
    }

    void PanelButton::draw_button(const Rect& box) const
    {
        const bool disabled = state == DISABLED, pressed = state == PRESSED;
        const int height = std::min<int>(box.height(), button_height());
        const int top = box.t() + (box.height() - height) / 2 + (pressed ? 1 : 0);
        const auto face = make_rect(box.l(), box.r(), top, top + height);
        const auto upper = make_rect(face.l(), face.r(), face.t(), face.b() - px(EDGE));
        const Color fill = variant == PRIMARY ? UIStyle::ORANGE : variant == SECONDARY ? UIStyle::STEEL : UIStyle::SLATE;
        const Color edge = variant == PRIMARY ? UIStyle::ORANGE_EDGE : variant == SECONDARY ? UIStyle::STEEL_EDGE :
            UIStyle::shade(UIStyle::SLATE, -0.2f);
        if (disabled || pressed)
            UIStyle::draw_rounded(face, UIStyle::CARD_RADIUS, disabled ? UIStyle::DISABLED : state_fill(fill));
        else
        {
            UIStyle::draw_rounded(face, UIStyle::CARD_RADIUS, edge);
            UIStyle::draw_rounded(upper, UIStyle::CARD_RADIUS, state_fill(fill));
        }
        TypeRole::draw_box(label, upper, label_box > 0 ? label_box : px(TypeRole::BUTTON), Text::CENTER,
            disabled ? UIStyle::DISABLED_TEXT : Color(Color::WHITE));
    }

    void PanelButton::draw_round(const Rect& box) const
    {
        const bool labelled = !label.empty();
        const auto face = labelled ? make_rect(box.l(), box.r(), box.t(), box.b() - LABEL_HEIGHT) : box;
        const auto circle = UIIcons::centered_square(face, px(ROUND_DIAMETER));
        const Color base = state == DISABLED ? UIStyle::DISABLED : selected ? UIStyle::ORANGE : UIStyle::STEEL;
        UIStyle::draw_circle(circle, state_fill(base));
        if (glyph)
            UIIcons::draw_glyph_in(*glyph, UIIcons::glyph_bounds(circle, ROUND_GLYPH_PERCENT));
        else if (icon.is_valid() && circle.width() > 0)
        {
            // Fit the art into the inner 60% of the circle, at most doubled.
            const auto native = icon.get_dimensions();
            const float inner = circle.width() * 0.6f;
            const float scale = std::min({inner / native.x(), inner / native.y(), 2.0f});
            const Point<int16_t> size(static_cast<int16_t>(native.x() * scale), static_cast<int16_t>(native.y() * scale));
            const Point<int16_t> center(circle.get_horizontal().center(), circle.get_vertical().center());
            icon.draw(DrawArgument(center - size / 2 + icon.get_origin(), size));
        }
        if (labelled)
            draw_text_in(label, make_rect(box.l(), box.r(), circle.b(), circle.b() + LABEL_HEIGHT), Text::CENTER,
                state == DISABLED ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    void PanelButton::draw_tab(const Rect& box) const
    {
        const Color color = state == DISABLED ? UIStyle::DISABLED : selected ? UIStyle::ORANGE :
            state == MOUSEOVER || state == PRESSED ? UIStyle::TEXT : UIStyle::TEXT_MUTED;
        // The label and its count caption are centred together; the caption follows the label, its glyph box
        // bottom on the label's.
        const int spacing = caption.empty() ? 0 : px(GAP) / 2, after = spacing + caption.width();
        const int left = std::max<int>(box.l(), box.l() + (box.width() - label_width() - after) / 2);
        const auto line = make_rect(left, box.r() - after, box.t(), box.b());
        TypeRole::draw(label, line, TypeRole::TAB, Text::LEFT, color);
        if (!caption.empty())
        {
            const auto font = caption.metrics();
            const int bottom = box.get_vertical().center() + px(TypeRole::TAB) / 2;
            const int right = left + std::min<int>(label_width(), line.width()) + spacing;
            draw_text_in(caption, make_rect(right, box.r(), bottom - font.ascent - font.descent, bottom), Text::LEFT,
                UIStyle::TEXT_MUTED);
        }
        if (selected)
            UIStyle::draw_rounded(make_rect(box.l() + px(UNDERLINE_INSET), box.r() - px(UNDERLINE_INSET),
                box.b() - px(UNDERLINE), box.b()), 1, UIStyle::ORANGE);
    }

    void PanelButton::draw_nav(const Rect& box) const
    {
        if (selected) UIStyle::draw_rounded(box, 0, UIStyle::ORANGE);
        else if (state == MOUSEOVER || state == PRESSED) UIStyle::draw_rounded(box, 0, state_fill(UIStyle::NAV));
        // The caption line sits above the label line, the pair centred; a locked row puts a lock glyph before
        // its label, centred together with it.
        const auto font = caption.metrics();
        const int above = caption.empty() ? 0 : font.ascent + font.descent, height = px(TypeRole::NAV);
        const int top = box.get_vertical().center() - (above + height) / 2;
        const Color color = selected ? Color(Color::WHITE) : UIStyle::NAV_TEXT;
        if (above > 0) draw_text_in(caption, make_rect(box.l(), box.r(), top, top + above), Text::CENTER, color);
        const bool locked = state == DISABLED;
        const int lock = px(LOCK), before = locked ? lock + px(GAP) / 2 : 0;
        const int left = std::max<int>(box.l(), box.l() + (box.width() - label_width() - before) / 2);
        const auto line = make_rect(left + before, box.r(), top + above, top + above + height);
        if (locked)
        {
            const int middle = line.get_vertical().center();
            UIIcons::draw_glyph_in(UIIcons::Glyph::LOCK, make_rect(left, left + lock, middle - lock / 2,
                middle - lock / 2 + lock), UIStyle::NAV_TEXT);
        }
        TypeRole::draw(label, line, TypeRole::NAV, Text::LEFT, color);
    }

    void PanelButton::draw_toggle(const Rect& box) const
    {
        const auto track = centered(box, px(TOGGLE_WIDTH), px(TOGGLE_HEIGHT));
        if (track.empty()) return;
        const Color base = state == DISABLED ? UIStyle::DISABLED : selected ? UIStyle::STEEL : TOGGLE_OFF;
        UIStyle::draw_rounded(track, track.height() / 2, state_fill(base));
        const int inset = px(KNOB_INSET), knob = track.height() - 2 * inset;
        const int left = selected ? track.r() - inset - knob : track.l() + inset;
        UIStyle::draw_circle(make_rect(left, left + knob, track.t() + inset, track.b() - inset), Color::WHITE);
    }

    Rect PanelButton::bounds(Point<int16_t> parentpos) const
    {
        return {area.getlt() + parentpos, area.getrb() + parentpos};
    }

    void PanelButton::set_area(const Rect& new_area)
    {
        area = new_area;
    }

    void PanelButton::set_icon(const Texture& new_icon)
    {
        icon = new_icon;
    }

    void PanelButton::set_glyph(UIIcons::Glyph value)
    {
        glyph = value;
    }

    void PanelButton::set_label(const std::string& text)
    {
        label.change_text(text);
    }

    void PanelButton::set_caption(const std::string& text)
    {
        caption.change_text(text);
    }

    void PanelButton::set_variant(Variant value)
    {
        variant = value;
    }

    void PanelButton::set_enabled(bool enabled)
    {
        if (!enabled) state = DISABLED;
        else if (state == DISABLED) state = NORMAL;
    }

    void PanelButton::set_selected(bool value)
    {
        selected = value;
    }

    bool PanelButton::is_selected() const
    {
        return selected;
    }

    int16_t PanelButton::label_width() const
    {
        return shape == ROUND ? label.width() :
            static_cast<int16_t>(std::ceil(label.width() * TypeRole::scale(label, role())));
    }

    int16_t PanelButton::natural_width() const
    {
        return std::max<int16_t>(px(shape == BUTTON ? MIN_BUTTON : TARGET),
            static_cast<int16_t>(label_width() + 2 * px(LABEL_PADDING)));
    }

    int16_t PanelButton::place_row(const std::vector<PanelButton*>& row, const Rect& area, bool fill)
    {
        if (row.empty()) return area.r();
        const int gap = px(GAP), count = static_cast<int>(row.size());
        const int even = std::max(0, (area.width() - (count - 1) * gap) / count);
        std::vector<int> widths;
        int total = (count - 1) * gap;
        for (const auto* button : row)
        {
            widths.push_back(fill ? even : button->natural_width());
            total += widths.back();
        }
        const bool even_split = fill || total > area.width();
        int right = area.r();
        for (int i = 0; i < count; ++i)
        {
            // An even split gives the rounding remainder to the leftmost button.
            const int left = even_split && i == count - 1 ? area.l() : right - (even_split ? even : widths[i]);
            row[i]->set_area({static_cast<int16_t>(left), static_cast<int16_t>(right), area.t(), area.b()});
            right = left - gap;
        }
        return static_cast<int16_t>(right + gap);
    }

    PanelFrame PanelFrame::compute(const Rect& usable, double ui_per_css, bool nav, bool tabs, bool touch, bool card)
    {
        const auto css = [ui_per_css](double value) { return static_cast<int>(std::ceil(value * ui_per_css)); };
        // The card keeps 2% of the height above and below and 5% of the width at the sides, and is at most
        // 1.78 times as wide as it is tall.
        const int height = card ? usable.height() - 2 * (usable.height() * 2 / 100) : usable.height();
        const int width = card ? std::min(usable.width() - 2 * (usable.width() * 5 / 100), height * 178 / 100) :
            usable.width();
        const int l = usable.l() + (usable.width() - width) / 2, t = usable.t() + (usable.height() - height) / 2;
        const int r = l + width, b = t + height;
        const int header = std::max(height * 115 / 1000, css(40));
        PanelFrame frame;
        frame.card = make_rect(l, r, t, b);
        frame.header = make_rect(l, r, t, t + header);
        frame.close = make_rect(r - header, r, t, t + header);
        frame.title = make_rect(l + css(16), r - header, t, t + header);
        const int left = nav ? l + std::max(width * 17 / 100, css(96)) : l;
        if (nav)
        {
            frame.nav = make_rect(l, left, t + header, b);
            frame.nav_row = static_cast<int16_t>(std::max(height * 12 / 100, css(40)));
        }
        const int strip = tabs ? css(touch ? TARGET : 40) : 0;
        if (tabs) frame.tabs = make_rect(left, r, t + header, t + header + strip);
        frame.body = make_rect(left, r, t + header + strip, b);
        return frame;
    }

    UIPanel::UIPanel(const std::string& title_text, const std::vector<std::string>& tabs, TabStyle tab_style)
        : UIWindow({0, 0}), title(Text::A13B, Text::LEFT, Text::WHITE, title_text), style(tab_style),
          full_title(title_text)
    {
        for (const auto glyph : {UIIcons::Glyph::CLOSE, UIIcons::Glyph::CHEVRON_UP, UIIcons::Glyph::CHEVRON_DOWN})
        {
            chrome.push_back(std::make_unique<PanelButton>(PanelButton::GLYPH));
            chrome.back()->set_glyph(glyph);
        }
        for (const auto& label : tabs)
            chrome.push_back(std::make_unique<PanelButton>(style == NAVIGATION ? PanelButton::NAV : PanelButton::TAB,
                label));
        if (chrome.size() > FIRST_TAB) chrome[FIRST_TAB]->set_selected(true);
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

    void UIPanel::open()
    {
        active = true;
        claim();
    }

    void UIPanel::toggle_active()
    {
        UIWindow::toggle_active();
        if (active) claim();
    }

    void UIPanel::draw(float alpha) const
    {
        draw_frame();
        for (const auto& control : chrome)
            control->draw(position);
        draw_content(alpha);
        UIWindow::draw(alpha);
    }

    void UIPanel::draw_frame() const
    {
        UIStyle::draw_rounded(Constants::usable_ui(), 0, UIStyle::BACKDROP);
        UIStyle::draw_rounded(frame.card, 0, UIStyle::BODY);
        UIStyle::draw_rounded(frame.header, 0, UIStyle::HEADER);
        TypeRole::draw(title, frame.title, TypeRole::TITLE, Text::LEFT);
        UIStyle::draw_rounded(frame.nav, 0, UIStyle::NAV);
        UIStyle::draw_rounded(frame.tabs, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(frame.tabs.l(), frame.tabs.r(), frame.tabs.b() - 1, frame.tabs.b()), 0,
            UIStyle::DIVIDER);
    }

    void UIPanel::update()
    {
        if (!art_loaded)
        {
            art_loaded = true;
            load_art();
        }
        UIWindow::update();
    }

    void UIPanel::update_screen(int16_t, int16_t)
    {
        const auto& usable = Constants::usable_ui();
        const bool tabs = std::any_of(chrome.begin() + FIRST_TAB, chrome.end(),
            [](const auto& button) { return button->is_visible(); });
        frame = PanelFrame::compute(usable, Constants::ui_per_css(),
            tabs && style == NAVIGATION, tabs && style == UNDERLINE, Constants::touch_first(), centred_card());
        // Bounds cover the whole canvas so the backdrop takes every press; content stays inside the card.
        const auto screen = Constants::screen_ui();
        position = screen.getlt();
        dimension = screen.getrb() - screen.getlt();
        chrome[CLOSE]->set_area(relative(frame.close));
        title.change_text(full_title);
        fit_text(title, static_cast<int16_t>(frame.title.width() / TypeRole::scale(title, TypeRole::TITLE)));
        layout_tabs();
        const int pad = px(PADDING);
        content_area = make_rect(frame.body.l() + pad, frame.body.r() - pad, frame.body.t() + pad, frame.body.b() - pad);
        layout_content();
    }

    void UIPanel::layout_tabs()
    {
        std::vector<PanelButton*> tabs;
        for (size_t i = FIRST_TAB; i < chrome.size(); ++i)
            if (chrome[i]->is_visible()) tabs.push_back(chrome[i].get());
        chrome[NAV_UP]->set_active(false);
        chrome[NAV_DOWN]->set_active(false);
        const int count = static_cast<int>(tabs.size());
        if (count == 0) return;

        if (style == UNDERLINE)
        {
            const auto& strip = frame.tabs;
            for (int i = 0; i < count; ++i)
                tabs[i]->set_area(relative(make_rect(strip.l() + strip.width() * i / count,
                    strip.l() + strip.width() * (i + 1) / count, strip.t(), strip.b())));
            return;
        }

        // Navigation rows; chevrons take the top and bottom when the rows overflow.
        const auto& nav = frame.nav;
        const int row = std::max<int>(1, frame.nav_row);
        int top = nav.t(), bottom = nav.b();
        if (count * row > nav.height())
        {
            const int chevron = px(CHEVRON);
            chrome[NAV_UP]->set_active(true);
            chrome[NAV_DOWN]->set_active(true);
            chrome[NAV_UP]->set_area(relative(make_rect(nav.l(), nav.r(), top, top + chevron)));
            chrome[NAV_DOWN]->set_area(relative(make_rect(nav.l(), nav.r(), bottom - chevron, bottom)));
            top += chevron;
            bottom -= chevron;
        }
        const int fits = std::max(1, (bottom - top) / row);
        nav_first = std::min<size_t>(nav_first, static_cast<size_t>(std::max(0, count - fits)));
        chrome[NAV_UP]->set_enabled(nav_first > 0);
        chrome[NAV_DOWN]->set_enabled(static_cast<int>(nav_first) + fits < count);
        for (int i = 0; i < count; ++i)
        {
            const int slot = i - static_cast<int>(nav_first);
            tabs[i]->set_area(slot < 0 || slot >= fits ? Rect() :
                relative(make_rect(nav.l(), nav.r(), top + slot * row, top + (slot + 1) * row)));
        }
    }

    void UIPanel::scroll_nav(int rows)
    {
        nav_first = static_cast<size_t>(std::max(0, static_cast<int>(nav_first) + rows));
        layout_tabs();
    }

    void UIPanel::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape && active) close();
    }

    Rect UIPanel::relative(const Rect& screen) const
    {
        return {screen.getlt() - position, screen.getrb() - position};
    }

    Rect UIPanel::body() const
    {
        return frame.body;
    }

    Rect UIPanel::content() const
    {
        return content_area;
    }

    std::vector<Rect> UIPanel::panes(const std::vector<int>& percents) const
    {
        std::vector<Rect> result;
        int left = frame.body.l();
        for (size_t i = 0; i < percents.size(); ++i)
        {
            const int right = i + 1 == percents.size() ? frame.body.r() : left + frame.body.width() * percents[i] / 100;
            result.push_back(make_rect(left, right, frame.body.t(), frame.body.b()));
            left = right;
        }
        return result;
    }

    Rect UIPanel::header_actions() const
    {
        const int title_width = static_cast<int>(std::ceil(title.width() * TypeRole::scale(title, TypeRole::TITLE)));
        return make_rect(frame.title.l() + title_width + px(PADDING), frame.close.l(), frame.header.t(),
            frame.header.b());
    }

    std::array<Rect, 2> UIPanel::paired_content(int16_t min_width) const
    {
        const auto& area = content_area;
        const int16_t gap = px(GAP);
        if ((area.width() - gap) / 2 >= min_width)
        {
            const auto split = static_cast<int16_t>(area.l() + (area.width() - gap) / 2);
            return {{{area.l(), split, area.t(), area.b()},
                {static_cast<int16_t>(split + gap), area.r(), area.t(), area.b()}}};
        }
        const auto split = static_cast<int16_t>(area.t() + (area.height() - gap) / 2);
        return {{{area.l(), area.r(), area.t(), split},
            {area.l(), area.r(), static_cast<int16_t>(split + gap), area.b()}}};
    }

    PanelButton* UIPanel::tab_button(size_t index) const
    {
        return index + FIRST_TAB < chrome.size() ? chrome[index + FIRST_TAB].get() : nullptr;
    }

    Rect UIPanel::tab_bounds(size_t index) const
    {
        const auto* button = tab_button(index);
        return button && button->is_visible() && button->width() > 0 ? button->bounds(position) : Rect();
    }

    void UIPanel::set_tab_visible(size_t index, bool visible)
    {
        if (auto* button = tab_button(index); button && button->is_visible() != visible)
        {
            button->set_active(visible);
            update_screen(Constants::viewwidth(), Constants::viewheight());
        }
    }

    void UIPanel::set_tab_enabled(size_t index, bool enabled)
    {
        if (auto* button = tab_button(index))
            button->set_state(enabled ? Button::NORMAL : Button::DISABLED);
    }

    void UIPanel::set_tab_caption(size_t index, const std::string& caption)
    {
        if (auto* button = tab_button(index)) button->set_caption(caption);
    }

    void UIPanel::set_tab_label(size_t index, const std::string& label)
    {
        if (auto* button = tab_button(index)) button->set_label(label);
    }

    void UIPanel::place_button(uint16_t id, const Rect& screen)
    {
        static_cast<PanelButton&>(*buttons.at(id)).set_area(relative(screen));
    }

    size_t UIPanel::selected_tab() const
    {
        return tab;
    }

    void UIPanel::select_tab(size_t index)
    {
        if (index == tab || !tab_button(index)) return;
        tab_button(tab)->set_selected(false);
        tab = index;
        tab_button(tab)->set_selected(true);
        tab_changed(tab);
    }

    UIElement::CursorResult UIPanel::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        PanelButton* hit = nullptr;
        size_t index = 0;
        for (size_t i = 0; i < chrome.size(); ++i)
        {
            auto& control = *chrome[i];
            if (!control.is_visible() || control.width() <= 0) continue;
            const bool over = control.bounds(position).contains(cursorpos);
            if (over)
            {
                hit = &control;
                index = i;
            }
            if (control.get_state() != Button::DISABLED && (!down || control.get_state() != Button::PRESSED))
                control.set_state(over ? Button::MOUSEOVER : Button::NORMAL);
        }
        if (!hit)
        {
            // The backdrop claims every press outside the card and closes nothing.
            const auto result = UIWindow::send_window_cursor(down, cursorpos);
            return result.handled || frame.card.contains(cursorpos) ? result : CursorResult{Cursor::IDLE, true};
        }
        if (hit->get_state() == Button::DISABLED) return {Cursor::IDLE, true};

        const uint64_t press = UI::get().get_cursor_press_id();
        if (down && chrome_press != press)
        {
            chrome_press = press;
            hit->set_state(Button::PRESSED);
            Sound(Sound::BUTTONCLICK).play();
            if (index == CLOSE) close();
            else if (index == NAV_UP || index == NAV_DOWN) scroll_nav(index == NAV_UP ? -1 : 1);
            else select_tab(index - FIRST_TAB);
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

    DialogFrame DialogFrame::compute(const Rect& usable, double ui_per_css, int16_t body_height, bool touch)
    {
        const auto css = [ui_per_css](double value) { return static_cast<int>(std::ceil(value * ui_per_css)); };
        const int width = std::min(usable.width() * 8 / 10, css(DIALOG_WIDTH));
        const int header = css(DIALOG_HEADER), pad = css(16);
        const int footer = css(touch ? TARGET : BUTTON_HEIGHT) + 2 * pad;
        const int body = std::clamp<int>(body_height, 0, std::max(0, usable.height() - header - footer));
        const int left = usable.l() + (usable.width() - width) / 2;
        const int top = usable.t() + (usable.height() - header - body - footer) / 2;
        DialogFrame frame;
        frame.card = make_rect(left, left + width, top, top + header + body + footer);
        frame.header = make_rect(left, left + width, top, top + header);
        frame.close = make_rect(left + width - header, left + width, top, top + header);
        frame.body = make_rect(left, left + width, top + header, top + header + body);
        frame.footer = make_rect(left + pad, left + width - pad, top + header + body + pad,
            top + header + body + footer - pad);
        return frame;
    }

    void DialogFrame::draw(const Rect& screen, const Text& title) const
    {
        UIStyle::draw_rounded(screen, 0, UIStyle::BACKDROP);
        UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::BODY);
        // Square the header's lower corners by overlapping its rounded shape with a plain strip.
        UIStyle::draw_rounded(header, UIStyle::CARD_RADIUS, UIStyle::HEADER);
        UIStyle::draw_rounded(make_rect(header.l(), header.r(), header.b() - UIStyle::CARD_RADIUS, header.b()), 0,
            UIStyle::HEADER);
        TypeRole::draw(title, make_rect(header.l() + close.width(), header.r() - close.width(), header.t(), header.b()),
            TypeRole::TITLE, Text::CENTER);
    }

    void DialogFrame::place_buttons(PanelButton& primary, PanelButton* secondary, Point<int16_t> parent) const
    {
        const int gap = px(PADDING);
        const int primary_width = std::min<int>(primary.natural_width(), footer.width());
        const int secondary_width = secondary ? std::min<int>(secondary->natural_width(),
            std::max(0, footer.width() - primary_width - gap)) : 0;
        const int total = primary_width + (secondary ? gap + secondary_width : 0);
        const int left = footer.l() + (footer.width() - total) / 2;
        const auto place = [&](PanelButton& button, int l, int width) {
            const auto rect = make_rect(l, l + width, footer.t(), footer.b());
            button.set_area({rect.getlt() - parent, rect.getrb() - parent});
        };
        if (secondary) place(*secondary, left, secondary_width);
        place(primary, left + total - primary_width, primary_width);
    }
}
