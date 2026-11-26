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

#include "../Components/UnifiedHudLayout.h"

#include "../../Character/ExpTable.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        std::string fit_label(const std::string& value, Text::Font font, int16_t max_width)
        {
            Text measured(font, Text::LEFT, Text::WHITE, value);
            if (measured.width() <= max_width) return value;
            std::string result = value;
            while (!result.empty())
            {
                size_t cut = result.size() - 1;
                while (cut > 0 && (static_cast<unsigned char>(result[cut]) & 0xC0) == 0x80)
                    --cut;
                result.erase(cut);
                measured.change_text(result + "...");
                if (measured.width() <= max_width) return measured.get_text();
            }
            return "";
        }

        float clamped_ratio(int64_t value, int64_t maximum)
        {
            return maximum > 0 ? std::clamp(static_cast<float>(value) / maximum, 0.0f, 1.0f) : 0.0f;
        }
    }

    UIPlayerStatus::UIPlayerStatus(const CharStats& in_stats, const CharLook* in_look)
        : UIElement({}, {}), stats(in_stats), look(in_look)
    {
        nl::node mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        frame = MapleFrame(nl::nx::ui["UIToolTip.img"]["Item"]["Frame2"]);
        background = nl::nx::ui["UIWindow2.img"]["MiniMap"]["MaxMap"]["n"];
        gauge_background = Texture(mainbar["gaugeBackgrd"]);
        const auto gauge = [&](const char* name) {
            return Gauge(mainbar.resolve(std::string("gauge/") + name + "/0"),
                mainbar.resolve(std::string("gauge/") + name + "/1"),
                mainbar.resolve(std::string("gauge/") + name + "/2"), 137, 0.0f);
        };
        expbar = gauge("exp");
        hpbar = gauge("hp");
        mpbar = gauge("mp");

        exptext = {Text::A11M, Text::RIGHT, Text::WHITE};
        hptext = {Text::A11M, Text::RIGHT, Text::WHITE};
        mptext = {Text::A11M, Text::RIGHT, Text::WHITE};
        leveltext = {Text::A11M, Text::LEFT, Text::WHITE};
        namelabel = {Text::A13M, Text::LEFT, Text::WHITE};

        update_labels();
        update_layout();
    }

    void UIPlayerStatus::draw(float alpha) const
    {
        if (!exp_area.empty())
        {
            const auto origin = gauge_background.get_origin();
            gauge_background.draw_region({exp_area.getlt() + origin - Point<int16_t>(199, 16),
                {exp_area.width(), exp_area.height()}}, {199, 339, 16, 31});
            expbar.draw(DrawArgument(exp_area.getlt()).with_clip(exp_area));
            exptext.draw({static_cast<int16_t>(exp_area.get_horizontal().center() + exptext.width() / 2),
                static_cast<int16_t>(exp_area.t() + (exp_area.height() - exptext.height()) / 2)});
        }
        if (panel.empty()) return;

        // Use the minimap header's translucent interior without its top and bottom rails.
        background.draw_region({{static_cast<int16_t>(panel.l() + 6), static_cast<int16_t>(panel.t() + 6 - 14)},
            {static_cast<int16_t>(panel.width() - 12), static_cast<int16_t>(panel.height() - 12)}}, {0, 1, 14, 15});
        frame.draw_border(frame_anchor, frame_size.x(), frame_size.y());

        const auto portrait = static_cast<int16_t>(panel.height() - 16);
        int16_t gauge_x = static_cast<int16_t>(panel.l() + 8);
        if (look && panel.width() >= 3 * panel.height())
        {
            const Rectangle<int16_t> box{static_cast<int16_t>(panel.l() + 10),
                static_cast<int16_t>(panel.l() + 10 + portrait), static_cast<int16_t>(panel.t() + 8),
                static_cast<int16_t>(panel.t() + 8 + portrait)};
            look->draw_head(DrawArgument({static_cast<int16_t>(box.l() + portrait * 21 / 48),
                static_cast<int16_t>(box.b() + portrait * 22 / 48)}, true).with_clip(box), alpha);
            gauge_x = static_cast<int16_t>(box.r() + 9);
        }
        const auto gauge_width = static_cast<int16_t>(panel.r() - 8 - gauge_x);
        namelabel.draw({gauge_x, static_cast<int16_t>(panel.t() + 3)});
        leveltext.draw({static_cast<int16_t>(panel.r() - 10 - leveltext.width()), static_cast<int16_t>(panel.t() + 3)});

        const auto track_height = std::clamp<int16_t>((panel.height() - 25) / 2, 1, 16);
        const auto mp_top = static_cast<int16_t>(panel.b() - track_height - 6);
        const auto hp_top = static_cast<int16_t>(mp_top - track_height - 3);
        const auto origin = gauge_background.get_origin();
        for (const auto top : {hp_top, mp_top})
            gauge_background.draw_region({{static_cast<int16_t>(gauge_x + origin.x() - 199),
                static_cast<int16_t>(top + origin.y())}, {gauge_width, 0}}, {199, 339, 0, track_height});
        hpbar.draw({gauge_x, static_cast<int16_t>(hp_top + 3)});
        mpbar.draw({gauge_x, static_cast<int16_t>(mp_top + 3)});
        const auto center = static_cast<int16_t>(gauge_x + gauge_width / 2);
        hptext.draw({static_cast<int16_t>(center + hptext.width() / 2),
            static_cast<int16_t>(hp_top + (track_height - hptext.height()) / 2 - 2)});
        mptext.draw({static_cast<int16_t>(center + mptext.width() / 2),
            static_cast<int16_t>(mp_top + (track_height - mptext.height()) / 2 - 2)});
    }

    void UIPlayerStatus::update()
    {
        UIElement::update();
        update_labels();
        update_layout();
        expbar.update(exp_percent());
        hpbar.update(hp_percent());
        mpbar.update(mp_percent());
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
        expbar.set_width(exp_area.width());
        const auto exp_label_width = static_cast<int16_t>(std::max(1, exp_area.width() - 8));
        if (exptext.width() > exp_label_width)
            exptext.change_text(fit_label(exptext.get_text(), Text::A11M, exp_label_width));

        panel = layout.status;
        if (panel.empty()) return;
        frame_size = panel.getrb() - panel.getlt();
        for (int i = 0; i < 3; ++i)
        {
            const auto bounds = frame.bounds({}, frame_size.x(), frame_size.y());
            if (bounds.width() <= 0 || bounds.height() <= 0) break;
            frame_size += Point<int16_t>(panel.width() - bounds.width(), panel.height() - bounds.height());
        }
        frame_anchor = panel.getlt() - frame.bounds({}, frame_size.x(), frame_size.y()).getlt();

        const bool portrait = look && panel.width() >= 3 * panel.height();
        const auto gauge_x = static_cast<int16_t>(panel.l() + (portrait ? panel.height() + 3 : 8));
        const auto gauge_width = static_cast<int16_t>(panel.r() - 8 - gauge_x);
        hpbar.set_width(gauge_width);
        mpbar.set_width(gauge_width);
        const auto name_width = static_cast<int16_t>(std::max(0, panel.r() - 18 - leveltext.width() - gauge_x));
        if (namelabel.width() > name_width)
            namelabel.change_text(fit_label(stats.get_name(), Text::A13M, name_width));
    }

    void UIPlayerStatus::update_labels()
    {
        namelabel.change_text(stats.get_name());
        std::string expstring = std::to_string(100 * exp_percent());
        exptext.change_text(std::to_string(stats.get_exp()) + "[" + expstring.substr(0, expstring.find('.') + 3) + "%]");
        hptext.change_text("[" + std::to_string(stats.get_stat(Maplestat::HP)) + "/" +
            std::to_string(stats.get_total(Equipstat::HP)) + "]");
        mptext.change_text("[" + std::to_string(stats.get_stat(Maplestat::MP)) + "/" +
            std::to_string(stats.get_total(Equipstat::MP)) + "]");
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
