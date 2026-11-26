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
#include "../Components/ActionButton.h"
#include "../Components/UIStyle.h"

#include "../../Constants.h"
#include "../../Net/Packets/PlayerPackets.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 4;
        constexpr double PADDING = 8;
        constexpr double BAR = 20;
        constexpr double TWO_COLUMNS = 420;
        constexpr size_t STATS_TAB = 1;

        int16_t px(double css) { return Constants::ui_pixels(css); }
    }

    UIStatsinfo::UIStatsinfo(const CharStats& st) : UIPanel("Character", TABS), stats(st)
    {
        static constexpr const char* LABELS[NUMLABELS] = {
            "Name", "Job", "Guild", "Fame", "Damage", "HP", "MP", "AP", "STR", "DEX", "INT", "LUK",
            "Attack", "Crit rate", "Min crit", "Max crit", "Boss dmg", "Ignore DEF", "Resist", "Stance",
            "W.DEF", "M.DEF", "Accuracy", "Avoid", "Speed", "Jump", "Honor"};
        for (size_t i = 0; i < NUMLABELS; ++i)
        {
            names[i] = Text(Text::A11M, Text::LEFT, Text::MUTED, LABELS[i]);
            statlabels[i] = Text(Text::A11M, Text::RIGHT, Text::SLATE);
        }
        for (uint16_t id : {BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK})
            buttons[id] = std::make_unique<ActionButton>(UIIcons::Glyph::PLUS, "");
        buttons[BT_DETAIL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Details", PanelButton::SECONDARY);

        update_ap();
        update_all_stats();
        set_detail(false);
        select_tab(STATS_TAB);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIStatsinfo::set_detail(bool visible)
    {
        showdetail = visible;
        static_cast<PanelButton&>(*buttons.at(BT_DETAIL)).set_selected(visible);
        entries = {{NAME, -1}, {JOB, -1}, {AP, -1}, {FAME, -1}, {HP, BT_HP}, {MP, BT_MP}, {STR, BT_STR},
            {DEX, BT_DEX}, {INT, BT_INT}, {LUK, BT_LUK}, {GUILD, -1}, {DAMAGE, -1}, {TOGGLE, BT_DETAIL}};
        if (visible)
            for (size_t stat = ATTACK; stat < NUMLABELS; ++stat)
                entries.push_back({static_cast<StatLabel>(stat), -1});
        layout_content();
    }

    void UIStatsinfo::layout_content()
    {
        const auto area = content();
        const int16_t target = px(TARGET), gap = px(GAP), pad = px(PADDING);
        const size_t columns = area.width() >= px(TWO_COLUMNS) ? 2 : 1;
        const int16_t list_right = static_cast<int16_t>(area.r() - px(BAR) - pad);
        const int16_t width = static_cast<int16_t>((list_right - area.l() - (columns - 1) * pad) / columns);
        const int16_t pitch = target + gap;
        const size_t visible = std::max<int>(1, (area.height() + gap) / pitch);

        scroll.set_extent((entries.size() + columns - 1) / columns, visible);
        scroll.set_area({static_cast<int16_t>(list_right + pad), area.r(), area.t(),
            static_cast<int16_t>(area.t() + visible * pitch - gap)});

        for (auto& entry : buttons)
            entry.second->set_active(false);
        placed.clear();
        for (size_t row = 0; row < visible; ++row)
            for (size_t column = 0; column < columns; ++column)
            {
                const size_t index = (scroll.first() + row) * columns + column;
                if (index >= entries.size()) break;
                const auto left = static_cast<int16_t>(area.l() + column * (width + pad));
                const auto top = static_cast<int16_t>(area.t() + row * pitch);
                const Rectangle<int16_t> cell(left, static_cast<int16_t>(left + width), top,
                    static_cast<int16_t>(top + target));
                placed.push_back({index, cell});

                const int button = entries[index].button;
                if (button < 0) continue;
                const bool toggle = button == BT_DETAIL;
                const Rectangle<int16_t> screen(toggle ? cell.l() : static_cast<int16_t>(cell.r() - target), cell.r(),
                    top, static_cast<int16_t>(top + target));
                auto& control = static_cast<PanelButton&>(*buttons.at(static_cast<uint16_t>(button)));
                control.set_area({screen.getlt() - position, screen.getrb() - position});
                control.set_active(true);
            }
    }

    void UIStatsinfo::draw_content(float) const
    {
        const int16_t pad = px(PADDING), target = px(TARGET);
        scroll.draw();
        for (const auto& item : placed)
        {
            const Entry& entry = entries[item.entry];
            const auto& cell = item.bounds;
            UIStyle::draw_rounded(cell, UIStyle::CARD_RADIUS, UIStyle::CARD);
            if (entry.stat == TOGGLE) continue;

            const auto middle = cell.get_vertical().center();
            names[entry.stat].draw({static_cast<int16_t>(cell.l() + pad),
                static_cast<int16_t>(middle - names[entry.stat].height() / 2)});
            statlabels[entry.stat].draw({static_cast<int16_t>(cell.r() - pad - (entry.button >= 0 ? target : 0)),
                static_cast<int16_t>(middle - statlabels[entry.stat].height() / 2)});
        }
    }

    void UIStatsinfo::tab_changed(size_t tab)
    {
        if (tab == STATS_TAB) return;
        UI::get().send_menu(KeyAction::EQUIPS);
        select_tab(STATS_TAB);
    }

    UIElement::CursorResult UIStatsinfo::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            layout_content();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIStatsinfo::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            layout_content();
            return down;
        }
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIStatsinfo::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        layout_content();
    }

    void UIStatsinfo::update_all_stats()
    {
        update_stat(Maplestat::JOB);
        update_stat(Maplestat::FAME);
        update_simple(AP, Maplestat::AP);
        if (hasap ^ (stats.get_stat(Maplestat::AP) > 0))
        {
            update_ap();
        }

        statlabels[NAME].change_text(stats.get_name());
        statlabels[GUILD].change_text("");

        statlabels[HP].change_text(std::to_string(stats.get_stat(Maplestat::HP)) + " / " + std::to_string(stats.get_total(Equipstat::HP)));
        statlabels[MP].change_text(std::to_string(stats.get_stat(Maplestat::MP)) + " / " + std::to_string(stats.get_total(Equipstat::MP)));

        update_basevstotal(STR, Maplestat::STR, Equipstat::STR);
        update_basevstotal(DEX, Maplestat::DEX, Equipstat::DEX);
        update_basevstotal(INT, Maplestat::INT, Equipstat::INT);
        update_basevstotal(LUK, Maplestat::LUK, Equipstat::LUK);

        statlabels[DAMAGE].change_text(std::to_string(stats.get_mindamage()) + " ~ " + std::to_string(stats.get_maxdamage()));
        statlabels[DAMAGE].change_color(stats.is_damage_buffed() ? Text::RED : Text::SLATE);

        update_buffed(ATTACK, Equipstat::WATK);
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
        case BT_DETAIL:
            set_detail(!showdetail);
            break;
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
        const bool nowap = stats.get_stat(Maplestat::AP) > 0;
        // Beginner AP assignment is controlled by the server: when starter AP
        // is manual, Cosmic exposes spendable AP through the normal stat pool.
        // Keep the buttons available and let the current AP value decide
        // whether they are usable.
        for (uint16_t id : {BT_HP, BT_MP, BT_STR, BT_DEX, BT_INT, BT_LUK})
            buttons.at(id)->set_state(nowap ? Button::NORMAL : Button::DISABLED);

        hasap = nowap;
    }

    void UIStatsinfo::update_simple(StatLabel label, Maplestat::Id stat)
    {
        statlabels[label].change_text(std::to_string(stats.get_stat(stat)));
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
