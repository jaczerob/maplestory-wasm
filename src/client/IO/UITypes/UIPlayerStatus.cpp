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
#include "../../Util/Misc.h"

#include <algorithm>
#include <cmath>

namespace jrc
{
    namespace
    {
        constexpr int BADGE_KEY = 0x42414447;
        constexpr int BADGE_EDGE_KEY = 0x42414445;
        constexpr int16_t BAR_RADIUS = 3;
        // Black at 55 % behind the EXP label, fading out to the right.
        constexpr Color LABEL_STRIP{0x0000008Cu};

        float clamped_ratio(int64_t value, int64_t maximum)
        {
            return maximum > 0 ? std::clamp(static_cast<float>(value) / maximum, 0.0f, 1.0f) : 0.0f;
        }

        Rectangle<int16_t> make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Shield of size w x h at the origin: rounded top corners, sides tapering to a rounded point.
        bool in_shield(double x, double y, double w, double h)
        {
            if (w <= 0 || h <= 0 || x < 0 || x > w || y < 0 || y > h) return false;
            const double corner = w * 0.2, shoulder = h * 0.62;
            if (y < corner && std::hypot(std::max({corner - x, x - (w - corner), 0.0}), corner - y) > corner)
                return false;
            return y <= shoulder || std::abs(x - w / 2) <= (w / 2) * (h - y) / (h - shoulder);
        }

        // Shield coverage, minus the shield inset by edge when edge is positive.
        std::vector<uint8_t> shield_rgba(int16_t w, int16_t h, double edge)
        {
            const auto mask = UIStyle::coverage_mask(w, h, [=](double x, double y) {
                return in_shield(x, y, w, h) && (edge <= 0 || !in_shield(x - edge, y - edge, w - 2 * edge, h - 2.6 * edge));
            });
            std::vector<uint8_t> rgba(mask.size() * 4, 255);
            for (size_t i = 0; i < mask.size(); ++i) rgba[i * 4 + 3] = mask[i];
            return rgba;
        }

        std::string grouped(int32_t value)
        {
            std::string digits = std::to_string(std::max(0, value));
            string_format::split_number(digits);
            return digits;
        }
    }

    UIPlayerStatus::UIPlayerStatus(const CharStats& in_stats)
        : UIElement({}, {}), stats(in_stats),
          exptext(Text::A11B, Text::LEFT, Text::WHITE), hptext(Text::A11B, Text::LEFT, Text::WHITE),
          mptext(Text::A11B, Text::LEFT, Text::WHITE), lvtext(Text::A11M, Text::LEFT, Text::WHITE, "Lv"),
          leveltext(Text::A18M, Text::LEFT, Text::WHITE), namelabel(Text::A12B, Text::LEFT, Text::WHITE)
    {
        update_labels();
        update_layout();
    }

    void UIPlayerStatus::draw(float) const
    {
        UIStyle::draw_bar(exp_area, 0, exp_percent(), UIStyle::EXP);
        UIStyle::draw_fade(exp_strip, LABEL_STRIP, 0, 100);
        draw_text_in(exptext, exp_label_area, Text::LEFT, UIStyle::EXP_TEXT, true);
        if (panel.empty()) return;

        const auto edge = static_cast<double>(Constants::hud_pixels(2));
        UIStyle::draw_generated(BADGE_KEY, badge, UIStyle::BADGE,
            [w = badge.width(), h = badge.height()]() { return shield_rgba(w, h, 0); });
        UIStyle::draw_generated(BADGE_EDGE_KEY, badge, UIStyle::BADGE_EDGE,
            [w = badge.width(), h = badge.height(), edge]() { return shield_rgba(w, h, edge); });
        // "Lv" in the top band and the level below it, both above the shield's point.
        const auto band = [this](int from, int to) {
            return make_rect(badge.l(), badge.r(), badge.t() + badge.height() * from / 13, badge.t() + badge.height() * to / 13);
        };
        draw_text_in(lvtext, band(1, 4), Text::CENTER);
        draw_text_in(leveltext, band(4, 9), Text::CENTER);

        draw_text_in(namelabel, name_area, Text::LEFT, Color::WHITE, true);
        UIStyle::draw_bar(hp_area, BAR_RADIUS, hp_percent(), UIStyle::HP);
        UIStyle::draw_bar(mp_area, BAR_RADIUS, mp_percent(), UIStyle::MP);
        draw_text_in(hptext, hp_area, Text::RIGHT, Color::WHITE, true);
        draw_text_in(mptext, mp_area, Text::RIGHT, Color::WHITE, true);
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
        exp_strip = layout.exp_label;
        exp_label_area = make_rect(layout.exp_label.l() + Constants::hud_pixels(8), layout.exp_label.r(),
            layout.exp_label.t(), layout.exp_label.b());
        fit_text(exptext, exp_label_area.width());

        panel = layout.status;
        badge = layout.badge;
        name_area = layout.name;
        hp_area = layout.hp_bar;
        mp_area = layout.mp_bar;
        fit_text(namelabel, name_area.width());
        fit_text(leveltext, badge.width());
        fit_text(hptext, hp_area.width());
        fit_text(mptext, mp_area.width());
    }

    void UIPlayerStatus::update_labels()
    {
        namelabel.change_text(stats.get_name());
        std::string percent = std::to_string(100 * exp_percent());
        exptext.change_text("EXP " + percent.substr(0, percent.find('.') + 3) + "%  Ch. " +
            std::to_string(stats.get_channel() + 1));
        hptext.change_text(grouped(stats.get_stat(Maplestat::HP)));
        mptext.change_text(grouped(stats.get_stat(Maplestat::MP)));
        leveltext.change_text(std::to_string(stats.get_stat(Maplestat::LEVEL)));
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
