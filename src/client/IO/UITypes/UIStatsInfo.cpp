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
#include "../../Net/PlayerInfo.h"
#include "../../Net/PlayerSkills.h"
#include "../../Net/FieldActions.h"
#include "../../Net/SpecialItems.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double BUTTON = 34;
        constexpr double PAD = 8;
        constexpr double GAP = 8;
        constexpr double INSET = 4;
        constexpr double TEXT_INSET = 10;
        constexpr double HEADING = 24;
        constexpr double CHIP = 22;
        constexpr double CHEVRON = 14;
        constexpr double LINE = 20;
        constexpr double TILE = 52;
        constexpr double FIGURE = 64;
        // Shares of the body: the table's and the character card's widths (the category buttons take the rest),
        // a category button's height and a row's height.
        constexpr int MIDDLE_PERCENT = 42;
        constexpr int SIDE_PERCENT = 35;
        constexpr int CATEGORY_PERCENT = 13;
        constexpr int ROW_PERCENT = 7;
        constexpr const char* CATEGORIES[] = {"Abilities", "Attack", "Defense", "Other"};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // SECTION category button with a chevron; NAV with white text while selected.
        class CategoryButton : public PanelButton
        {
        public:
            explicit CategoryButton(const std::string& text)
                : PanelButton(NAV), label(Text::A13B, Text::LEFT, Text::WHITE, text) {}

            void draw(Point<int16_t> parentpos) const override
            {
                const auto box = bounds(parentpos);
                if (!active || box.empty()) return;
                const float darken = state == PRESSED ? -0.10f : state == MOUSEOVER ? -0.06f : 0.0f;
                const Color text = is_selected() ? Color(Color::WHITE) : UIStyle::TEXT;
                UIStyle::draw_rounded(box, UIStyle::SLOT_RADIUS,
                    is_selected() ? UIStyle::NAV : UIStyle::shade(UIStyle::SECTION, darken));
                const int inset = px(TEXT_INSET), chevron = px(CHEVRON), glyph = box.r() - inset - chevron;
                const int top = box.get_vertical().center() - chevron / 2;
                TypeRole::draw(label, make_rect(box.l() + inset, glyph - inset / 2, box.t(), box.b()), TypeRole::NAV,
                    Text::LEFT, text);
                UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_RIGHT, make_rect(glyph, glyph + chevron, top,
                    top + chevron), text);
            }

        private:
            Text label;
        };
    }

    UIStatsinfo::UIStatsinfo(const CharStats& st, const CharLook* char_look)
        : UIPanel("Character Stats"), stats(st), look(char_look), level(Text::A12B, Text::LEFT, Text::ACCENT),
          damage(Text::A13B, Text::LEFT, Text::WHITE)
    {
        static constexpr const char* LABELS[NUMLABELS] = {
            "Name", "Job", "Fame", "AP", "Damage", "HP", "MP", "STR", "DEX", "INT", "LUK",
            "Attack", "Crit rate", "Min crit", "Max crit", "Boss dmg", "Ignore DEF", "Resist", "Stance",
            "W.DEF", "M.DEF", "Accuracy", "Avoid", "Speed", "Jump", "Honor"};
        for (size_t i = 0; i < NUMLABELS; ++i)
        {
            names[i] = Text(Text::A12M, Text::LEFT, Text::SLATE, LABELS[i]);
            statlabels[i] = Text(Text::A13B, Text::LEFT, Text::SLATE);
        }
        statlabels[JOB] = Text(Text::A12M, Text::LEFT, Text::SLATE);
        statlabels[AP] = Text(Text::A12B, Text::LEFT, Text::WHITE);
        statlabels[FAME] = Text(Text::A13B, Text::LEFT, Text::WHITE);
        for (size_t i = 0; i < NUM_CATEGORIES; ++i)
        {
            category_labels[i] = Text(Text::A13B, Text::LEFT, Text::SLATE, CATEGORIES[i]);
            buttons[static_cast<uint16_t>(BT_CATEGORY + i)] = std::make_unique<CategoryButton>(CATEGORIES[i]);
        }
        for (const auto& row : categories()[ABILITIES])
        {
            auto plus = std::make_unique<PanelButton>(PanelButton::ROUND);
            plus->set_glyph(UIIcons::Glyph::PLUS);
            buttons[static_cast<uint16_t>(row.button)] = std::move(plus);
        }

        buttons[BT_INFO] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Info", PanelButton::SECONDARY);
        buttons[BT_REDEEM] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Redeem EXP", PanelButton::SECONDARY);
        buttons[BT_AUTO] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Auto", PanelButton::SECONDARY);

        select_category(ABILITIES);
        update_all_stats();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    const std::array<std::vector<UIStatsinfo::Row>, UIStatsinfo::NUM_CATEGORIES>& UIStatsinfo::categories()
    {
        static const std::array<std::vector<Row>, NUM_CATEGORIES> ROWS{{
            {{HP, BT_HP}, {MP, BT_MP}, {STR, BT_STR}, {DEX, BT_DEX}, {INT, BT_INT}, {LUK, BT_LUK}},
            {{DAMAGE, -1}, {WATK, -1}, {ACCURACY, -1}, {CRIT, -1}, {MINCRIT, -1}, {MAXCRIT, -1}, {BDM, -1},
                {IGNOREDEF, -1}},
            {{WDEF, -1}, {MDEF, -1}, {AVOID, -1}, {RESIST, -1}, {STANCE, -1}},
            {{SPEED, -1}, {JUMP, -1}, {HONOR, -1}}}};
        return ROWS;
    }

    void UIStatsinfo::select_category(Category category)
    {
        if (category >= NUM_CATEGORIES) return;
        current = category;
        for (size_t i = 0; i < NUM_CATEGORIES; ++i)
            static_cast<PanelButton&>(*buttons.at(static_cast<uint16_t>(BT_CATEGORY + i))).set_selected(i == current);
        layout_content();
    }

    void UIStatsinfo::layout_content()
    {
        // Three columns: category buttons, the stat table, and the character card.
        const auto area = body();
        const int pad = px(PAD), gap = px(GAP), top = area.t() + pad, bottom = area.b() - pad;
        const bool touch = Constants::touch_first();
        side = make_rect(area.r() - pad - area.width() * SIDE_PERCENT / 100, area.r() - pad, top, bottom);
        list = make_rect(side.l() - gap - area.width() * MIDDLE_PERCENT / 100, side.l() - gap, top, bottom);
        nav = make_rect(area.l() + pad, list.l() - gap, top, bottom);

        const int button = std::max<int>(area.height() * CATEGORY_PERCENT / 100, px(touch ? TARGET : BUTTON));
        for (size_t i = 0; i < NUM_CATEGORIES; ++i)
        {
            const int button_top = nav.t() + static_cast<int>(i) * (button + gap);
            place_button(static_cast<uint16_t>(BT_CATEGORY + i), make_rect(nav.l(), nav.r(), button_top,
                button_top + button));
        }

        // Touch leaves out the category heading (the selected button names it) so rows with a + button can grow
        // toward a touch target in the space left; other rows are 7% of the body tall.
        heading = touch ? Rect() : make_rect(list.l(), list.r(), list.t(), list.t() + px(HEADING));
        const auto& entries = categories()[current];
        const int row = area.height() * ROW_PERCENT / 100, table_top = touch ? list.t() : heading.b();
        const auto plus_rows = static_cast<int>(std::count_if(entries.begin(), entries.end(),
            [](const Row& entry) { return entry.button >= 0; }));
        const int plain_rows = static_cast<int>(entries.size()) - plus_rows;
        const int tall = touch && plus_rows > 0 ?
            std::clamp<int>((list.b() - table_top - plain_rows * row) / plus_rows, row, px(TARGET)) : row;
        rows.clear();
        int row_top = table_top;
        for (const auto& entry : entries)
        {
            const int height = entry.button >= 0 ? tall : row;
            rows.push_back(make_rect(list.l(), list.r(), row_top, row_top + height));
            if (entry.button >= 0)
                place_button(static_cast<uint16_t>(entry.button), make_rect(list.r() - height, list.r(), row_top,
                    row_top + height));
            row_top += height;
        }
        update_ap();
        // Info, Redeem EXP, then Auto sit left of the AP chip in the header.
        const auto strip = header_actions();
        int right = ap_chip().l() - gap;
        for (const uint16_t id : {BT_INFO, BT_REDEEM, BT_AUTO})
            if (buttons.count(id))
            {
                const int left = std::max<int>(strip.l(), right - static_cast<PanelButton&>(*buttons.at(id)).natural_width());
                place_button(id, make_rect(left, right, strip.t(), strip.b()));
                right = left - gap;
            }
    }

    Rectangle<int16_t> UIStatsinfo::row_bounds(size_t row) const
    {
        return row < rows.size() ? rows[row] : Rect();
    }

    Rectangle<int16_t> UIStatsinfo::ap_chip() const
    {
        const auto strip = header_actions();
        const int height = px(CHIP), top = strip.get_vertical().center() - height / 2;
        return make_rect(strip.r() - chip_width(statlabels[AP], false), strip.r(), top, top + height);
    }

    void UIStatsinfo::draw_content(float) const
    {
        const int gap = px(GAP), inset = 2 * px(INSET);

        // The AP chip in the header; the category name over a divider (not on touch), then the striped table with
        // values left of the + column.
        draw_chip(ap_chip(), statlabels[AP], {}, true);
        if (!heading.empty())
        {
            draw_text_in(category_labels[current], heading, Text::LEFT);
            UIStyle::draw_rounded(make_rect(heading.l(), heading.r(), heading.b() - 1, heading.b()), 0,
                UIStyle::DIVIDER);
        }
        const int plus_column = hasap && current == ABILITIES ? buttons.at(BT_STR)->width() : 0;
        const auto& entries = categories()[current];
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            const auto& entry = entries[i];
            UIStyle::draw_rounded(row, 0, i % 2 ? UIStyle::WELL : UIStyle::CARD);
            const int value_right = row.r() - plus_column - gap;
            draw_text_in(names[entry.stat], make_rect(row.l() + px(TEXT_INSET), value_right, row.t(), row.b()),
                Text::LEFT);
            draw_text_in(statlabels[entry.stat], make_rect(row.l(), value_right, row.t(), row.b()), Text::RIGHT);
        }

        // Character card: the character on a soft backdrop, name, level with job, and Damage and Fame tiles.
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
            update_ap(); // Auto-Assign follows the job's primary stat.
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
        case BT_INFO:
            player_info::request_self();
            break;
        case BT_REDEEM:
            special_items::redeem();
            break;
        case BT_AUTO:
            field_actions::auto_assign(stats.get_stat(Maplestat::JOB), {stats.get_stat(Maplestat::LEVEL),
                stats.get_stat(Maplestat::STR), stats.get_stat(Maplestat::DEX), stats.get_stat(Maplestat::LUK)},
                stats.get_stat(Maplestat::AP));
            break;
        default:
            select_category(static_cast<Category>(id - BT_CATEGORY));
            break;
        }
        return Button::NORMAL;
    }

    void UIStatsinfo::send_apup(Maplestat::Id stat) const
    {
        if (stats.get_stat(Maplestat::AP) == 0)
            return;

        player_skills::spend_ap(stat);
        UI::get().disable();
    }

    void UIStatsinfo::update_ap()
    {
        // Beginner AP assignment is controlled by the server: when starter AP
        // is manual, Cosmic exposes spendable AP through the normal stat pool.
        // The buttons show on Abilities while any AP is available.
        hasap = stats.get_stat(Maplestat::AP) > 0;
        for (const auto& row : categories()[ABILITIES])
            buttons.at(static_cast<uint16_t>(row.button))->set_active(hasap && current == ABILITIES);
        // v83 AUTO_DISTRIBUTE_AP: only jobs with a primary stat.
        buttons.at(BT_AUTO)->set_active(hasap &&
            field_actions::primary_stat(stats.get_stat(Maplestat::JOB)) != Maplestat::LENGTH);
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
