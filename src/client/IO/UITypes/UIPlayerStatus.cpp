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
#include "UIPlayerStatus.h"

#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Character/ExpTable.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t PAD = 5;
        constexpr int16_t MIN_PAD = 2;
        constexpr int16_t ROW = 16;
        constexpr int16_t MIN_ROW = 12;
        constexpr int16_t ROW_GAP = 1;
        constexpr int16_t MAX_BAR = 14;
        constexpr int16_t MIN_LABEL_BAR = 10;
        constexpr int16_t PORTRAIT_RING = 2;

        float clamped_ratio(int64_t value, int64_t maximum)
        {
            return maximum > 0 ? std::clamp(static_cast<float>(value) / maximum, 0.0f, 1.0f) : 0.0f;
        }

        // Draw y that centers text's glyphs in extent; they sit about 25/32 of the layout height down.
        int16_t text_top(int16_t start, int16_t extent, const Text& text)
        {
            return static_cast<int16_t>(start + extent / 2 - text.height() * 25 / 32);
        }
    }

    UIPlayerStatus::UIPlayerStatus(const CharStats& in_stats, const CharLook* in_look)
        : UIElement({}, {}), stats(in_stats), look(in_look)
    {
        exptext = {Text::A11M, Text::CENTER, Text::WHITE};
        hptext = {Text::A11M, Text::CENTER, Text::WHITE};
        mptext = {Text::A11M, Text::CENTER, Text::WHITE};
        leveltext = {Text::A11B, Text::LEFT, Text::YELLOW};
        namelabel = {Text::A13M, Text::LEFT, Text::WHITE};

        update_labels();
        update_layout();
    }

    void UIPlayerStatus::draw_gauge(const Rectangle<int16_t>& bar, float fraction, const Color& fill,
        const Text& label) const
    {
        if (bar.width() <= 0 || bar.height() <= 0) return;
        UIStyle::draw_bar(bar, fraction, fill);
        if (bar.height() < MIN_LABEL_BAR) return;
        label.draw({bar.get_horizontal().center(), text_top(bar.t(), bar.height(), label)});
    }

    void UIPlayerStatus::draw(float alpha) const
    {
        draw_gauge(exp_area, exp_percent(), UIStyle::EXP_FILL, exptext);
        if (panel.empty()) return;

        UIStyle::draw_panel(panel, UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        if (!portrait.empty())
        {
            const auto size = portrait.width();
            UIStyle::draw_circle(portrait, UIStyle::CELL);
            look->draw_head(DrawArgument({static_cast<int16_t>(portrait.l() + size * 21 / 48),
                static_cast<int16_t>(portrait.b() + size * 22 / 48)}, true).with_clip(portrait), alpha);
            UIStyle::draw_ring(portrait, PORTRAIT_RING, UIStyle::PANEL_BORDER);
        }
        namelabel.draw(name_pos);
        UIStyle::draw_panel(badge, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::ACCENT);
        leveltext.draw({static_cast<int16_t>(badge.l() + PAD), text_top(badge.t(), badge.height(), leveltext)});
        draw_gauge(hp_area, hp_percent(), UIStyle::HP_FILL, hptext);
        draw_gauge(mp_area, mp_percent(), UIStyle::MP_FILL, mptext);
    }

    void UIPlayerStatus::update()
    {
        UIElement::update();
        update_labels();
        update_layout();
    }

    void UIPlayerStatus::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIPlayerStatus::is_in_range(Point<int16_t> cursorpos) const
    {
        return panel.contains(cursorpos);
    }

    UIElement::Type UIPlayerStatus::get_type() const
    {
        return TYPE;
    }

    Rectangle<int16_t> UIPlayerStatus::panel_bounds() const
    {
        return panel;
    }

    void UIPlayerStatus::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
        exp_area = layout.exp;
        fit_text(exptext, static_cast<int16_t>(std::max(1, exp_area.width() - 8)));

        panel = layout.status;
        portrait = badge = hp_area = mp_area = {};
        if (panel.empty()) return;

        // Short desktop panels tighten padding and the name row so the bars stay tall enough for labels.
        const auto pad = std::clamp<int16_t>(panel.height() / 14, MIN_PAD, PAD);
        const int inner = panel.height() - 2 * pad;
        const auto bar = static_cast<int16_t>(std::clamp((inner - MIN_ROW - 2 * ROW_GAP) / 2, 4, int{MAX_BAR}));
        const auto row = static_cast<int16_t>(std::clamp(inner - 2 * bar - 2 * ROW_GAP, int{MIN_ROW}, int{ROW}));
        const auto diameter = static_cast<int16_t>(inner);
        const bool with_portrait = look && panel.width() >= 3 * panel.height();
        if (with_portrait)
            portrait = {static_cast<int16_t>(panel.l() + pad), static_cast<int16_t>(panel.l() + pad + diameter),
                static_cast<int16_t>(panel.t() + pad), static_cast<int16_t>(panel.t() + pad + diameter)};
        const auto left = static_cast<int16_t>(with_portrait ? portrait.r() + pad : panel.l() + pad);
        const auto right = static_cast<int16_t>(panel.r() - pad);
        const auto row_top = static_cast<int16_t>(panel.t() + pad);

        const auto badge_width = static_cast<int16_t>(std::min<int>(leveltext.width() + 2 * PAD, right - left));
        badge = {static_cast<int16_t>(right - badge_width), right, row_top, static_cast<int16_t>(row_top + row)};
        fit_text(leveltext, static_cast<int16_t>(std::max(1, badge_width - 2 * PAD)));
        fit_text(namelabel, static_cast<int16_t>(std::max(0, badge.l() - pad - left)));
        name_pos = {left, text_top(row_top, row, namelabel)};

        const auto mp_top = static_cast<int16_t>(panel.b() - pad - bar);
        const auto hp_top = static_cast<int16_t>(mp_top - ROW_GAP - bar);
        mp_area = {left, right, mp_top, static_cast<int16_t>(mp_top + bar)};
        hp_area = {left, right, hp_top, static_cast<int16_t>(hp_top + bar)};
        const auto bar_width = static_cast<int16_t>(std::max(1, right - left - 8));
        fit_text(hptext, bar_width);
        fit_text(mptext, bar_width);
    }

    void UIPlayerStatus::update_labels()
    {
        namelabel.change_text(stats.get_name());
        std::string percent = std::to_string(100 * exp_percent());
        exptext.change_text(percent.substr(0, percent.find('.') + 3) + "%");
        hptext.change_text(std::to_string(stats.get_stat(Maplestat::HP)) + " / " +
            std::to_string(stats.get_total(Equipstat::HP)));
        mptext.change_text(std::to_string(stats.get_stat(Maplestat::MP)) + " / " +
            std::to_string(stats.get_total(Equipstat::MP)));
        leveltext.change_text("Lv. " + std::to_string(stats.get_stat(Maplestat::LEVEL)));
    }

    float UIPlayerStatus::exp_percent() const
    {
        const int16_t level = stats.get_stat(Maplestat::LEVEL);
        if (level >= ExpTable::LEVELCAP) return 0.0f;
        return clamped_ratio(stats.get_exp(), ExpTable::values[level]);
    }

    float UIPlayerStatus::hp_percent() const
    {
        return clamped_ratio(stats.get_stat(Maplestat::HP), stats.get_total(Equipstat::HP));
    }

    float UIPlayerStatus::mp_percent() const
    {
        return clamped_ratio(stats.get_stat(Maplestat::MP), stats.get_total(Equipstat::MP));
    }
}
