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
        constexpr double ROW = 36;
        constexpr double GROUP = 64;
        constexpr double PAD = 12;
        constexpr double GAP = 8;
        constexpr double BAR = 12;
        constexpr double CHEVRON = 14;
        constexpr double LINE = 20;
        constexpr double CHIP = 26;
        // Unselected group cards.
        constexpr Color GROUP_FILL{0xA9ACB1FFu};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }
    }

    UIStatsinfo::UIStatsinfo(const CharStats& st, const CharLook* char_look)
        : UIPanel("Character"), stats(st), look(char_look), level(Text::A12B, Text::LEFT, Text::ACCENT)
    {
        static constexpr const char* LABELS[NUMLABELS] = {
            "Name", "Job", "Fame", "AP", "Damage", "HP", "MP", "STR", "DEX", "INT", "LUK",
            "Attack", "Crit rate", "Min crit", "Max crit", "Boss dmg", "Ignore DEF", "Resist", "Stance",
            "W.DEF", "M.DEF", "Accuracy", "Avoid", "Speed", "Jump", "Honor"};
        static constexpr const char* GROUPS[NUM_GROUPS] = {"Base", "Attack", "Defense", "Other"};
        for (size_t i = 0; i < NUMLABELS; ++i)
        {
            names[i] = Text(Text::A12M, Text::LEFT, Text::SLATE, LABELS[i]);
            statlabels[i] = Text(Text::A12M, Text::LEFT, Text::SLATE);
        }
        statlabels[NAME] = Text(Text::A13B, Text::LEFT, Text::SLATE);
        statlabels[AP] = Text(Text::A11B, Text::LEFT, Text::WHITE);
        statlabels[FAME] = Text(Text::A11B, Text::LEFT, Text::WHITE);
        for (size_t i = 0; i < NUM_GROUPS; ++i)
            group_labels[i] = Text(Text::A12B, Text::LEFT, Text::WHITE, GROUPS[i]);
        for (uint16_t id : {BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK})
        {
            auto plus = std::make_unique<PanelButton>(PanelButton::ROUND);
            plus->set_glyph(UIIcons::Glyph::PLUS);
            buttons[id] = std::move(plus);
        }

        update_all_stats();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    const std::vector<UIStatsinfo::Row>& UIStatsinfo::group_rows(size_t group)
    {
        static const std::array<std::vector<Row>, NUM_GROUPS> ROWS{{
            {{HP, BT_HP}, {MP, BT_MP}, {STR, BT_STR}, {DEX, BT_DEX}, {INT, BT_INT}, {LUK, BT_LUK}},
            {{DAMAGE, -1}, {WATK, -1}, {ACCURACY, -1}, {CRIT, -1}, {MINCRIT, -1}, {MAXCRIT, -1}, {BDM, -1},
                {IGNOREDEF, -1}},
            {{WDEF, -1}, {MDEF, -1}, {AVOID, -1}, {RESIST, -1}, {STANCE, -1}},
            {{SPEED, -1}, {JUMP, -1}, {HONOR, -1}}}};
        return ROWS[group];
    }

    void UIStatsinfo::layout_content()
    {
        const auto split = panes({20, 42, 38});
        const int pad = px(PAD), gap = px(GAP);

        const auto& nav = split[0];
        const int card = std::clamp<int>((nav.height() - 2 * pad - (NUM_GROUPS - 1) * gap) / NUM_GROUPS,
            px(TARGET), px(GROUP));
        for (size_t i = 0; i < NUM_GROUPS; ++i)
        {
            const int top = nav.t() + pad + static_cast<int>(i) * (card + gap);
            groups[i] = make_rect(nav.l() + pad, nav.r(), top, top + card);
        }

        const auto& middle = split[1];
        row_height = px(Constants::touch_first() ? TARGET : ROW);
        list = make_rect(middle.l() + pad, middle.r() - pad - px(BAR) - gap, middle.t() + pad, middle.b() - pad);
        const size_t visible = std::max(1, list.height() / std::max<int>(1, row_height));
        scroll.set_extent(group_rows(shown).size(), visible);
        scroll.set_area(make_rect(list.r() + gap, list.r() + gap + px(BAR), list.t(),
            list.t() + static_cast<int>(visible) * row_height));
        side = split[2];
        layout_rows();
    }

    void UIStatsinfo::layout_rows()
    {
        const auto& rows = group_rows(BASE);
        for (size_t i = 0; i < rows.size() && shown == BASE; ++i)
            if (const auto row = row_bounds(i); !row.empty())
                place_button(static_cast<uint16_t>(rows[i].button), make_rect(row.r() - row_height, row.r(), row.t(), row.b()));
        update_ap();
    }

    Rectangle<int16_t> UIStatsinfo::row_bounds(size_t row) const
    {
        if (row < scroll.first() || row >= group_rows(shown).size())
            return {};
        const int slot = static_cast<int>(row - scroll.first());
        if ((slot + 1) * row_height > list.height())
            return {};
        const int top = list.t() + slot * row_height;
        return make_rect(list.l(), list.r(), top, top + row_height);
    }

    void UIStatsinfo::draw_content(float) const
    {
        const int pad = px(PAD), gap = px(GAP);
        const auto header = header_actions();
        const int chip = px(CHIP), chip_top = header.get_vertical().center() - chip / 2;
        draw_chip(make_rect(header.r() - chip_width(statlabels[AP], false), header.r(), chip_top, chip_top + chip),
            statlabels[AP], {}, true);

        // Groups: the selected card is NAV, the others grey, each with a chevron.
        const int chevron = px(CHEVRON);
        for (size_t i = 0; i < NUM_GROUPS; ++i)
        {
            const auto& card = groups[i];
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, i == shown ? UIStyle::NAV : GROUP_FILL);
            draw_text_in(group_labels[i], make_rect(card.l() + pad, card.r() - pad - chevron, card.t(), card.b()),
                Text::LEFT);
            const int top = card.get_vertical().center() - chevron / 2;
            UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_RIGHT,
                make_rect(card.r() - pad - chevron, card.r() - pad, top, top + chevron));
        }

        // Rows: label left, value right (before the AP button), a divider below.
        const auto& rows = group_rows(shown);
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto row = row_bounds(i);
            if (row.empty()) continue;
            const int value_right = row.r() - (rows[i].button >= 0 ? row_height : 0) - gap;
            draw_text_in(names[rows[i].stat], make_rect(row.l() + gap, value_right, row.t(), row.b()), Text::LEFT);
            draw_text_in(statlabels[rows[i].stat], make_rect(row.l() + gap, value_right, row.t(), row.b()), Text::RIGHT);
            UIStyle::draw_rounded(make_rect(row.l(), row.r(), row.b() - 1, row.b()), 0, UIStyle::DIVIDER);
        }
        scroll.draw();

        // Preview pane: the character on a soft backdrop, name, level and job, and the fame chip.
        const auto screen = Constants::screen_ui();
        UIStyle::draw_rounded(make_rect(side.l(), screen.r(), side.t(), screen.b()), 0, UIStyle::CARD);
        const auto backdrop = make_rect(side.l() + pad, side.r() - pad, side.t() + pad,
            side.t() + pad + side.height() * 55 / 100);
        UIStyle::draw_rounded(backdrop, UIStyle::CARD_RADIUS, UIStyle::WELL);
        if (look)
            look->draw({backdrop.get_horizontal().center(), static_cast<int16_t>(backdrop.b() - 2 * pad)}, false,
                Stance::STAND1, Expression::DEFAULT);

        const int line = px(LINE), center = side.get_horizontal().center();
        int top = backdrop.b() + gap;
        draw_text_in(statlabels[NAME], make_rect(side.l(), side.r(), top, top + line), Text::CENTER);
        top += line;
        const auto& job = statlabels[JOB];
        const int left = center - (level.width() + gap / 2 + job.width()) / 2;
        draw_text_in(level, make_rect(left, left + level.width(), top, top + line), Text::LEFT);
        draw_text_in(job, make_rect(left + level.width() + gap / 2, side.r(), top, top + line), Text::LEFT);
        top += line + gap;
        const int fame = chip_width(statlabels[FAME], false);
        draw_chip(make_rect(center - fame / 2, center - fame / 2 + fame, top, top + chip), statlabels[FAME]);
    }

    void UIStatsinfo::show_group(size_t index)
    {
        if (index >= NUM_GROUPS || index == shown) return;
        shown = index;
        scroll.reset();
        layout_content();
    }

    UIElement::CursorResult UIStatsinfo::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            layout_rows();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        for (size_t i = 0; i < NUM_GROUPS; ++i)
            if (groups[i].contains(cursorpos))
            {
                if (down) show_group(i);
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
            statlabels[FAME].change_text("Fame " + std::to_string(static_cast<int16_t>(stats.get_stat(Maplestat::FAME))));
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
        const auto& rows = group_rows(BASE);
        for (size_t i = 0; i < rows.size(); ++i)
            buttons.at(static_cast<uint16_t>(rows[i].button))->set_active(hasap && shown == BASE && !row_bounds(i).empty());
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
