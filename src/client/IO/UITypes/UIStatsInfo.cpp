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
#include "UIStatsInfo.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Character/Look/CharLook.h"
#include "../../Net/Packets/PlayerPackets.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double MIN_ROW = 20;
        constexpr double MAX_ROW = 32;
        constexpr double BAND = 24;
        constexpr double PAD = 8;
        constexpr double GAP = 8;
        constexpr double INSET = 4;
        // Row labels line up with the section band's label.
        constexpr double TEXT_INSET = 10;
        constexpr double BAR = 4;
        constexpr double LINE = 20;
        constexpr double TILE = 52;
        constexpr double CHIP = 28;
        constexpr double FIGURE = 64;
        // The character card takes this share of the body width, within limits.
        constexpr int SIDE_PERCENT = 30;
        constexpr double MIN_SIDE = 160;
        constexpr double MAX_SIDE = 280;
        // Sections alternate between two columns: Base and Defense left, Attack and Other right.
        constexpr size_t COLUMNS = 2;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    UIStatsinfo::UIStatsinfo(const CharStats& st, const CharLook* char_look)
        : UIPanel("Character"), stats(st), look(char_look), level(Text::A12B, Text::LEFT, Text::ACCENT),
          damage(Text::A13B, Text::LEFT, Text::WHITE)
    {
        static constexpr const char* LABELS[NUMLABELS] = {
            "Name", "Job", "Fame", "AP", "Damage", "HP", "MP", "STR", "DEX", "INT", "LUK",
            "Attack", "Crit rate", "Min crit", "Max crit", "Boss dmg", "Ignore DEF", "Resist", "Stance",
            "W.DEF", "M.DEF", "Accuracy", "Avoid", "Speed", "Jump", "Honor"};
        static constexpr const char* SECTIONS[NUM_SECTIONS] = {"Base", "Attack", "Defense", "Other"};
        for (size_t i = 0; i < NUMLABELS; ++i)
        {
            names[i] = Text(Text::A12M, Text::LEFT, Text::SLATE, LABELS[i]);
            statlabels[i] = Text(Text::A12M, Text::LEFT, Text::SLATE);
        }
        statlabels[NAME] = Text(Text::A13B, Text::LEFT, Text::SLATE);
        statlabels[AP] = Text(Text::A12B, Text::LEFT, Text::WHITE);
        statlabels[FAME] = Text(Text::A13B, Text::LEFT, Text::WHITE);
        for (size_t i = 0; i < NUM_SECTIONS; ++i)
            section_labels[i] = Text(Text::A12B, Text::LEFT, Text::WHITE, SECTIONS[i]);
        for (uint16_t id : {BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK})
        {
            auto plus = std::make_unique<PanelButton>(PanelButton::ROUND);
            plus->set_glyph(UIIcons::Glyph::PLUS);
            buttons[id] = std::move(plus);
        }

        update_all_stats();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    const std::array<std::vector<UIStatsinfo::Row>, UIStatsinfo::NUM_SECTIONS>& UIStatsinfo::sections()
    {
        static const std::array<std::vector<Row>, NUM_SECTIONS> SECTIONS{{
            {{HP, BT_HP}, {MP, BT_MP}, {STR, BT_STR}, {DEX, BT_DEX}, {INT, BT_INT}, {LUK, BT_LUK}},
            {{DAMAGE, -1}, {WATK, -1}, {ACCURACY, -1}, {CRIT, -1}, {MINCRIT, -1}, {MAXCRIT, -1}, {BDM, -1},
                {IGNOREDEF, -1}},
            {{WDEF, -1}, {MDEF, -1}, {AVOID, -1}, {RESIST, -1}, {STANCE, -1}},
            {{SPEED, -1}, {JUMP, -1}, {HONOR, -1}}}};
        return SECTIONS;
    }

    void UIStatsinfo::layout_content()
    {
        const auto area = body();
        const int pad = px(PAD), gap = px(GAP), inset = px(INSET), band = px(BAND);
        const int side_width = std::clamp<int>(area.width() * SIDE_PERCENT / 100, px(MIN_SIDE), px(MAX_SIDE));
        side = make_rect(area.l() + pad, area.l() + pad + side_width, area.t() + pad, area.b() - pad);
        list = make_rect(side.r() + gap, area.r() - pad, area.t() + pad, area.b() - pad);

        // Rows take the height that fills the taller column, within limits; AP rows keep touch targets.
        const auto& all = sections();
        step = static_cast<int16_t>(px(MAX_ROW));
        for (size_t column = 0; column < COLUMNS; ++column)
        {
            int fixed = -gap, count = 0;
            for (size_t s = column; s < NUM_SECTIONS; s += COLUMNS)
            {
                fixed += band + 2 * inset + gap;
                count += static_cast<int>(all[s].size());
            }
            step = static_cast<int16_t>(std::min<int>(step, (list.height() - fixed) / count));
        }
        step = std::max<int16_t>(step, px(MIN_ROW));
        const int ap_row = Constants::touch_first() ? std::max<int>(step, px(TARGET)) : step;

        // Section cards stack down their column: a band, then the rows.
        const int width = (list.width() - gap) / static_cast<int>(COLUMNS);
        std::array<int, COLUMNS> tops{list.t(), list.t()};
        rows.clear();
        for (size_t s = 0; s < NUM_SECTIONS; ++s)
        {
            const int left = list.l() + static_cast<int>(s % COLUMNS) * (width + gap), top = tops[s % COLUMNS];
            bands[s] = make_rect(left + inset, left + width - inset, top + inset, top + inset + band);
            int bottom = bands[s].b();
            for (const auto& row : all[s])
            {
                const int height = row.button >= 0 ? ap_row : step;
                rows.push_back(make_rect(left + inset, left + width - inset, bottom, bottom + height));
                bottom += height;
            }
            cards[s] = make_rect(left, left + width, top, bottom + inset);
            tops[s % COLUMNS] = cards[s].b() + gap;
        }

        // Scrolls in steps of one row; the bar sits in the right padding.
        const int overflow = std::max(0, *std::max_element(tops.begin(), tops.end()) - gap - list.b());
        const int visible = list.height() / step;
        scroll.set_extent(visible + (overflow + step - 1) / step, visible);
        const int bar = list.r() + (pad - px(BAR)) / 2;
        scroll.set_area(make_rect(bar, bar + px(BAR), list.t(), list.b()));
        layout_rows();
    }

    void UIStatsinfo::layout_rows()
    {
        const auto& base = sections()[BASE];
        for (size_t i = 0; i < base.size(); ++i)
            if (const auto row = row_bounds(i); !row.empty())
                place_button(static_cast<uint16_t>(base[i].button), make_rect(row.r() - row.height(), row.r(), row.t(),
                    row.b()));
        update_ap();
    }

    Rectangle<int16_t> UIStatsinfo::row_bounds(size_t row) const
    {
        if (row >= rows.size())
            return {};
        const auto& box = rows[row];
        const int top = box.t() - offset(), bottom = box.b() - offset();
        if (top < list.t() || bottom > list.b())
            return {};
        return make_rect(box.l(), box.r(), top, bottom);
    }

    Rectangle<int16_t> UIStatsinfo::section_bounds(size_t section) const
    {
        if (section >= NUM_SECTIONS)
            return {};
        const auto& card = cards[section];
        return make_rect(card.l(), card.r(), std::max<int>(card.t() - offset(), list.t()),
            std::min<int>(card.b() - offset(), list.b()));
    }

    void UIStatsinfo::draw_content(float) const
    {
        const int gap = px(GAP), inset = 2 * px(INSET);
        const auto header = header_actions();
        const int chip = px(CHIP), chip_top = header.get_vertical().center() - chip / 2;
        draw_chip(make_rect(header.r() - chip_width(statlabels[AP], false), header.r(), chip_top, chip_top + chip),
            statlabels[AP], {}, true);

        // Character card: Damage and Fame tiles at the bottom, name and level with job above them, and the
        // character on a soft backdrop filling the rest.
        UIStyle::draw_rounded(side, UIStyle::CARD_RADIUS, UIStyle::CARD);
        const int line = px(LINE), center = side.get_horizontal().center();
        const auto tiles = make_rect(side.l() + inset, side.r() - inset, side.b() - inset - px(TILE), side.b() - inset);
        const int name_top = tiles.t() - inset - 2 * line;
        const auto backdrop = make_rect(side.l() + inset, side.r() - inset, side.t() + inset, name_top - inset);
        draw_backdrop(backdrop);
        if (look)
            look->draw({center, static_cast<int16_t>(std::min<int>(backdrop.b() - inset,
                (backdrop.t() + backdrop.b() + px(FIGURE)) / 2))}, false, Stance::STAND1, Expression::DEFAULT);
        draw_text_in(statlabels[NAME], make_rect(side.l(), side.r(), name_top, name_top + line), Text::CENTER);
        const auto& job = statlabels[JOB];
        const int left = center - (level.width() + gap / 2 + job.width()) / 2, level_top = name_top + line;
        draw_text_in(level, make_rect(left, left + level.width(), level_top, level_top + line), Text::LEFT);
        draw_text_in(job, make_rect(left + level.width() + gap / 2, side.r(), level_top, level_top + line), Text::LEFT);
        UIStyle::draw_rounded(tiles, UIStyle::CARD_RADIUS, UIStyle::WELL);
        const int middle = tiles.get_vertical().center();
        UIStyle::draw_rounded(make_rect(center, center + 1, tiles.t() + inset, tiles.b() - inset), 0, UIStyle::DIVIDER);
        const auto tile = [&](const Text& label, const Text& value, int l, int r) {
            draw_text_in(label, make_rect(l, r, tiles.t() + inset / 2, middle), Text::CENTER);
            draw_text_in(value, make_rect(l, r, middle, tiles.b() - inset / 2), Text::CENTER, UIStyle::ORANGE);
        };
        tile(names[DAMAGE], damage, tiles.l(), center);
        tile(names[FAME], statlabels[FAME], center, tiles.r());

        // Sections: white cards with a band, then label and value rows (the value before any AP button).
        for (size_t s = 0; s < NUM_SECTIONS; ++s)
        {
            UIStyle::draw_rounded(section_bounds(s), UIStyle::CARD_RADIUS, UIStyle::CARD);
            const auto band = make_rect(bands[s].l(), bands[s].r(), bands[s].t() - offset(), bands[s].b() - offset());
            if (band.t() >= list.t() && band.b() <= list.b())
                draw_section(band, section_labels[s]);
        }
        size_t index = 0;
        for (const auto& section : sections())
            for (size_t i = 0; i < section.size(); ++i, ++index)
            {
                const auto row = row_bounds(index);
                if (row.empty()) continue;
                const auto& entry = section[i];
                const int value_right = row.r() - (entry.button >= 0 && hasap ? row.height() : 0) - gap / 2;
                const auto text = make_rect(row.l() + px(TEXT_INSET), value_right, row.t(), row.b());
                draw_text_in(names[entry.stat], text, Text::LEFT);
                draw_text_in(statlabels[entry.stat], text, Text::RIGHT);
                if (i + 1 < section.size())
                    UIStyle::draw_rounded(make_rect(row.l(), row.r(), row.b() - 1, row.b()), 0, UIStyle::DIVIDER);
            }
        scroll.draw();
    }

    UIElement::CursorResult UIStatsinfo::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            layout_rows();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIStatsinfo::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            layout_rows();
            return down;
        }
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIStatsinfo::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        layout_rows();
    }

    void UIStatsinfo::update_all_stats()
    {
        update_stat(Maplestat::JOB);
        update_stat(Maplestat::FAME);
        statlabels[AP].change_text("AP " + std::to_string(stats.get_stat(Maplestat::AP)));
        update_ap();

        statlabels[NAME].change_text(stats.get_name());
        level.change_text("Lv. " + std::to_string(stats.get_stat(Maplestat::LEVEL)));

        statlabels[HP].change_text(std::to_string(stats.get_stat(Maplestat::HP)) + " / " + std::to_string(stats.get_total(Equipstat::HP)));
        statlabels[MP].change_text(std::to_string(stats.get_stat(Maplestat::MP)) + " / " + std::to_string(stats.get_total(Equipstat::MP)));

        update_basevstotal(STR, Maplestat::STR, Equipstat::STR);
        update_basevstotal(DEX, Maplestat::DEX, Equipstat::DEX);
        update_basevstotal(INT, Maplestat::INT, Equipstat::INT);
        update_basevstotal(LUK, Maplestat::LUK, Equipstat::LUK);

        statlabels[DAMAGE].change_text(std::to_string(stats.get_mindamage()) + " ~ " + std::to_string(stats.get_maxdamage()));
        statlabels[DAMAGE].change_color(stats.is_damage_buffed() ? Text::RED : Text::SLATE);
        damage.change_text(statlabels[DAMAGE].get_text());

        update_buffed(WATK, Equipstat::WATK);
        update_buffed(WDEF, Equipstat::WDEF);
        update_buffed(MDEF, Equipstat::MDEF);
        update_buffed(ACCURACY, Equipstat::ACC);
        update_buffed(AVOID, Equipstat::AVOID);

        statlabels[CRIT     ].change_text(std::to_string(static_cast<int32_t>(stats.get_critical()   * 100)) + "%");
        statlabels[MINCRIT  ].change_text(std::to_string(static_cast<int32_t>(stats.get_mincrit()    * 100)) + "%");
        statlabels[MAXCRIT  ].change_text(std::to_string(static_cast<int32_t>(stats.get_maxcrit()    * 100)) + "%");
        statlabels[BDM      ].change_text(std::to_string(static_cast<int32_t>(stats.get_bossdmg()    * 100)) + "%");
        statlabels[IGNOREDEF].change_text(std::to_string(static_cast<int32_t>(stats.get_ignoredef()  * 100)) + "%");
        statlabels[RESIST   ].change_text(std::to_string(static_cast<int32_t>(stats.get_resistance() * 100)) + "%");
        statlabels[STANCE   ].change_text(std::to_string(static_cast<int32_t>(stats.get_stance()     * 100)) + "%");
        statlabels[SPEED    ].change_text(std::to_string(stats.get_total(Equipstat::SPEED))                  + "%");
        statlabels[JUMP     ].change_text(std::to_string(stats.get_total(Equipstat::JUMP))                   + "%");
        statlabels[HONOR    ].change_text(std::to_string(stats.get_honor())                                       );
    }

    void UIStatsinfo::update_stat(Maplestat::Id stat)
    {
        switch (stat)
        {
        case Maplestat::JOB:
            statlabels[JOB].change_text(stats.get_jobname());
            break;
        case Maplestat::FAME:
            // Fame is signed on the wire, although the shared stat store uses uint16_t.
            statlabels[FAME].change_text(std::to_string(static_cast<int16_t>(stats.get_stat(Maplestat::FAME))));
            break;
        default:
            break;
        }
    }

    Button::State UIStatsinfo::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case BT_HP:
            send_apup(Maplestat::MAXHP);
            break;
        case BT_MP:
            send_apup(Maplestat::MAXMP);
            break;
        case BT_STR:
            send_apup(Maplestat::STR);
            break;
        case BT_DEX:
            send_apup(Maplestat::DEX);
            break;
        case BT_INT:
            send_apup(Maplestat::INT);
            break;
        case BT_LUK:
            send_apup(Maplestat::LUK);
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIStatsinfo::send_apup(Maplestat::Id stat) const
    {
        if (stats.get_stat(Maplestat::AP) == 0)
            return;

        SpendApPacket(stat).dispatch();
        UI::get().disable();
    }

    void UIStatsinfo::update_ap()
    {
        // Beginner AP assignment is controlled by the server: when starter AP
        // is manual, Cosmic exposes spendable AP through the normal stat pool.
        // The buttons show on base stats in view while any AP is available.
        hasap = stats.get_stat(Maplestat::AP) > 0;
        const auto& base = sections()[BASE];
        for (size_t i = 0; i < base.size(); ++i)
            buttons.at(static_cast<uint16_t>(base[i].button))->set_active(hasap && !row_bounds(i).empty());
    }

    void UIStatsinfo::update_basevstotal(StatLabel label, Maplestat::Id bstat, Equipstat::Id tstat)
    {
        int32_t base  = stats.get_stat(bstat);
        int32_t total = stats.get_total(tstat);
        int32_t delta = total - base;

        std::string stattext = std::to_string(total);
        if (delta)
        {
            stattext += " (" + std::to_string(base);
            if (delta > 0)
            {
                stattext += " + " + std::to_string(delta);
            }
            else if (delta < 0)
            {
                stattext += " - " + std::to_string(-delta);
            }
            stattext += ")";
        }
        statlabels[label].change_text(stattext);
    }

    void UIStatsinfo::update_buffed(StatLabel label, Equipstat::Id stat)
    {
        int32_t total = stats.get_total(stat);
        int32_t delta = stats.get_buffdelta(stat);

        statlabels[label].change_color(delta > 0 ? Text::RED : delta < 0 ? Text::BLUE : Text::SLATE);
        std::string stattext = std::to_string(total);
        if (delta)
        {
            stattext += " (" + std::to_string(total - delta);
            if (delta > 0)
            {
                stattext += " + " + std::to_string(delta);
            }
            else if (delta < 0)
            {
                stattext += " - " + std::to_string(-delta);
            }
            stattext += ")";
        }
        statlabels[label].change_text(stattext);
    }
}
