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
#include "UISkillBook.h"

#include "UIKeyConfig.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Character/SkillId.h"
#include "../../Constants.h"
#include "../../Data/JobData.h"
#include "../../Data/SkillData.h"
#include "../../Net/Packets/PlayerPackets.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS metrics; at the 450-tall UI (1.25 UI px per CSS px) cards are 76 px with a 60 px tile and 80 x 28
        // buttons under a 45 px tab strip. Touch targets stay 44 CSS px.
        constexpr double PAD = 8;
        constexpr double GAP = 6;
        // Between the grid's cells, as on the action bar.
        constexpr double CELL_GAP = 4;
        constexpr double TARGET = 44;
        constexpr double STRIP = 36;
        constexpr double CARD = 61;
        constexpr double TILE = 48;
        constexpr double LINE = 15;
        constexpr double ACTION_WIDTH = 64;
        constexpr double ACTION_HEIGHT = 22.4;
        constexpr double MIN_TEXT = 56;
        constexpr double SP_BOX = 28;
        constexpr double BADGE = 16;
        constexpr double BADGE_TARGET = 24;
        constexpr double BAR = 6;
        constexpr double ARROW = 8;
        constexpr double PILL_PADDING = 8;
        constexpr double DOT = 6;
        // Level each job tier opens at (Beginner, 1st to 4th).
        constexpr std::array<int, 5> TIER_LEVELS{1, 10, 30, 70, 120};
        // Share of a tile or cell its skill icon fills.
        constexpr int TILE_ICON_PERCENT = 80;
        constexpr float CELL_ICON_SHARE = 0.6f;
        // Sampled from MSM's skill window.
        constexpr Color DESCRIPTION{0x377500FFu};
        constexpr Color PILL{0x68717AFFu};
        constexpr Color PLUS_TINT{0xFFFFFF99u};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        Rect inset(const Rect& box, int by)
        {
            return make_rect(box.l() + by, box.r() - by, box.t() + by, box.b() - by);
        }

        // Unbind badge on a cell's top-right corner, at most two fifths of the cell.
        Rect badge(const Rect& cell)
        {
            const int size = std::min<int>(px(BADGE), cell.width() * 2 / 5);
            const int x = cell.r() - cell.width() / 7, y = cell.t() + cell.height() / 7;
            return make_rect(x - size / 2, x - size / 2 + size, y - size / 2, y - size / 2 + size);
        }

        // The text as one paragraph, without the "[Master Level : N]" line the card already shows.
        std::string paragraph(std::string text)
        {
            for (const char* escape : {"\\n", "\\r"})
                for (size_t at = text.find(escape); at != std::string::npos; at = text.find(escape, at))
                    text.replace(at, 2, "\n");
            std::string joined;
            for (size_t start = 0; start < text.size();)
            {
                const size_t end = std::min(text.find_first_of("\r\n", start), text.size());
                const std::string line = text.substr(start, end - start);
                if (!line.empty() && line.rfind("[Master Level", 0) != 0)
                    joined += (joined.empty() ? "" : " ") + line;
                start = end + 1;
            }
            return joined;
        }

        // Stat rows (label, current, next) of a level and the next one; next is empty when unchanged or at max.
        std::vector<std::array<std::string, 3>> stat_table(const SkillData& data, int32_t level, bool has_next)
        {
            const auto& now = data.get_stats(level);
            const auto& next = data.get_stats(level + 1);
            std::vector<std::array<std::string, 3>> table{{"Skill Lv.", "Lv. " + std::to_string(level),
                has_next ? "Lv. " + std::to_string(level + 1) : ""}};
            // A stat shows when either level exceeds floor (counts default to 1).
            const auto add = [&](const char* label, int32_t a, int32_t b, const char* unit, int32_t floor = 0) {
                if (std::max(a, has_next ? b : a) <= floor) return;
                table.push_back({label, std::to_string(a) + unit, has_next && b != a ? std::to_string(b) + unit : ""});
            };
            add("MP Cost", now.mpcost, next.mpcost, "");
            add("HP Cost", now.hpcost, next.hpcost, "");
            add("Damage", std::lround(now.damage * 100), std::lround(next.damage * 100), "%");
            add("Magic ATT", now.matk, next.matk, "");
            add("Fixed Damage", now.fixdamage, next.fixdamage, "");
            add("Attacks", now.attackcount, next.attackcount, "", 1);
            add("Targets", now.mobcount, next.mobcount, "", 1);
            add("Mastery", now.mastery, next.mastery, "%");
            add("Duration", now.time, next.time, "s");
            return table;
        }

        // Draws texture stretched to a square of size centred in box.
        void draw_icon(const Texture& texture, const Rect& box, int size)
        {
            const Point<int16_t> lt(box.get_horizontal().center() - size / 2, box.get_vertical().center() - size / 2);
            texture.draw(DrawArgument(lt + texture.get_origin(), Point<int16_t>(size, size)));
        }

        class SkillDragType : public Icon::Type
        {
        public:
            explicit SkillDragType(int32_t in_skill_id)
                : skill_id(in_skill_id) {}

            void drop_on_stage() const override {}
            void drop_on_equips(Equipslot::Id) const override {}
            void drop_on_items(InventoryType::Id, Equipslot::Id, int16_t, bool) const override {}
            Keyboard::Mapping get_key_mapping() const override
            {
                return { KeyType::SKILL, skill_id };
            }

            void drop_on_bindings(Point<int16_t> cursorposition, bool remove) const override
            {
                if (auto keyconfig = UI::get().get_element<UIKeyConfig>())
                {
                    Keyboard::Mapping mapping{ KeyType::SKILL, skill_id };
                    if (remove)
                        keyconfig->unstage_mapping(mapping);
                    else
                        keyconfig->stage_mapping(cursorposition, mapping);
                }
            }

        private:
            int32_t skill_id;
        };
    }

    UISkillbook::Row::Row(int32_t skill_id)
        : id(skill_id), name(Text::A13B, Text::LEFT, Text::WHITE), level(Text::A12M, Text::LEFT, Text::WHITE),
          max(Text::A12M, Text::LEFT, Text::WHITE)
    {
        const SkillData& data = SkillData::get(id);
        passive = data.is_passive();
        data_masterlevel = data.get_masterlevel();
        drag_icon = std::make_unique<Icon>(std::make_unique<SkillDragType>(id), data.get_icon(SkillData::NORMAL), -1);
    }

    UISkillbook::UISkillbook(const CharStats& in_stats, const Skillbook& in_skillbook)
        : UIPanel("Skills", {"Beginner", "1st", "2nd", "3rd", "4th"}, NAVIGATION),
          stats(in_stats),
          skillbook(in_skillbook),
          quickslots(UI::get().get_keyboard(), nullptr, {}),
          sp_label(Text::A12M, Text::LEFT, Text::WHITE, "Skill Points"),
          sp_value(Text::A13B, Text::LEFT, Text::WHITE),
          equipped_label(Text::A11B, Text::LEFT, Text::WHITE, "Equipped"),
          empty_label(Text::A12M, Text::LEFT, Text::WHITE),
          message(Text::A11M, Text::LEFT, Text::WHITE)
    {
        for (uint16_t slot = 0; slot < MAX_ROWS; ++slot)
        {
            buttons[LEVEL0 + slot] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Level Up");
            buttons[EQUIP0 + slot] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Equip", PanelButton::SECONDARY);
            buttons[LEVEL0 + slot]->set_active(false);
            buttons[EQUIP0 + slot]->set_active(false);
        }
        buttons[TAB_ACTIVE] = std::make_unique<PanelButton>(PanelButton::TAB, "Active");
        buttons[TAB_PASSIVE] = std::make_unique<PanelButton>(PanelButton::TAB, "Passive");
        static_cast<PanelButton&>(*buttons[TAB_ACTIVE]).set_selected(true);

        change_job(stats.get_stat(Maplestat::JOB));
        change_sp(stats.get_stat(Maplestat::SP));
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UISkillbook::update()
    {
        UIPanel::update();
        quickslots.update();
        pages.refresh(quickslots, shown);
        if (stale)
            refresh();
    }

    void UISkillbook::close()
    {
        clear_tooltip();
        UIPanel::close();
    }

    void UISkillbook::refresh()
    {
        stale = false;
        rows.clear();
        std::array<size_t, 2> counts{};
        const auto joblevel = static_cast<Job::Level>(selected_tab());
        // Text room beside the tile: the name leaves the Equipped pill; the levels leave the buttons or, stacked,
        // share their line.
        const int pad = px(PAD), text = list.width() - px(BAR) - px(GAP) - 3 * pad - px(TILE);
        const int pill = equipped_label.width() + 2 * px(PILL_PADDING);
        const auto levels = static_cast<int16_t>(stacked ? (text - px(GAP)) / 2 : text - action_width - px(GAP));
        for (int32_t skill_id : JobData::get(job.get_subjob(joblevel)).get_skills())
        {
            const SkillData& data = SkillData::get(skill_id);
            if (skillbook.get_masterlevel(skill_id) == 0 && data.is_invisible())
                continue;
            ++counts[data.is_passive()];
            if (data.is_passive() != passive)
                continue;

            auto& row = rows.emplace_back(skill_id);
            const int32_t level = skillbook.get_level(skill_id), max = max_level(row);
            row.icon = data.get_icon(level > 0 ? SkillData::NORMAL : SkillData::DISABLED);
            row.name.change_text(data.get_name());
            row.level.change_text("Lv. " + std::to_string(level));
            row.max.change_text(max > 0 ? "Max Lv. " + std::to_string(max) : "");
            fit_text(row.name, static_cast<int16_t>(text - pill - px(GAP)));
            fit_text(row.level, levels);
            fit_text(row.max, levels);
        }
        if (selection >= static_cast<int>(rows.size()))
            selection = -1;
        static_cast<PanelButton&>(*buttons.at(TAB_ACTIVE)).set_caption(std::to_string(counts[0]));
        static_cast<PanelButton&>(*buttons.at(TAB_PASSIVE)).set_caption(std::to_string(counts[1]));
        empty_label.change_text(passive ? "No passive skills" : "No active skills");
        update_sp_label();
        build_detail();
        place_cards();
    }

    void UISkillbook::build_detail()
    {
        detail = {};
        if (selection < 0)
            return;
        const Row& row = rows[selection];
        const SkillData& data = SkillData::get(row.id);
        const int32_t level = skillbook.get_level(row.id), max = max_level(row);
        const int pad = px(PAD), gap = px(GAP);
        const auto width = static_cast<uint16_t>(std::max(px(TILE), static_cast<int16_t>(list.width() - px(BAR) - gap - 2 * pad)));

        detail.description = Text(Text::A12M, Text::LEFT, Text::WHITE, paragraph(data.get_desc()), width);
        for (const auto& cells : stat_table(data, level, level < max))
        {
            auto& line = detail.stats.emplace_back();
            for (size_t column = 0; column < cells.size(); ++column)
            {
                line[column] = Text(Text::A12M, Text::LEFT, Text::WHITE, cells[column]);
                fit_text(line[column], static_cast<int16_t>(width * (column == 0 ? 50 : 22) / 100));
            }
        }
        // Level 0 never has a description, so it gives the bundle's missing-description text.
        const std::string& missing = data.get_level_desc(0);
        for (int32_t at : {level, level + 1})
            if (at >= 1 && at <= max && data.get_level_desc(at) != missing)
                detail.levels.emplace_back(Text(Text::A12M, Text::LEFT, Text::WHITE,
                    "Lv. " + std::to_string(at) + ": " + paragraph(data.get_level_desc(at)), width),
                    at > level ? UIStyle::ORANGE : UIStyle::TEXT);

        int height = 2 * pad + detail.description.height() + gap + static_cast<int>(detail.stats.size()) * px(LINE);
        for (const auto& [text, color] : detail.levels)
            height += gap + text.height();
        detail.height = static_cast<int16_t>(height);
    }

    void UISkillbook::layout_content()
    {
        const auto split = panes({43, 57});
        const int pad = px(PAD), gap = px(GAP);
        const bool touch = Constants::touch_first();

        // Middle: a well holding the cells over the Skill Points box.
        well = inset(split[0], gap);
        const auto inner = inset(well, pad);
        sp_box = make_rect(inner.l(), inner.r(), inner.b() - px(SP_BOX), inner.b());
        const auto area = make_rect(inner.l(), inner.r(), inner.t(), sp_box.t() - gap);
        if (!touch || !place_arc(area))
            place_grid(area);
        pages.refresh(quickslots, shown);

        // Right: Active and Passive tabs over the cards and their scroll bar.
        const auto& right = split[1];
        strip = make_rect(right.l(), right.r(), right.t(), right.t() + px(touch ? TARGET : STRIP));
        const int middle_x = strip.get_horizontal().center();
        place_button(TAB_ACTIVE, make_rect(strip.l(), middle_x, strip.t(), strip.b()));
        place_button(TAB_PASSIVE, make_rect(middle_x, strip.r(), strip.t(), strip.b()));
        list = make_rect(right.l() + pad, right.r() - pad, strip.b() + pad, right.b() - pad);
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(), list.b()));

        // Cards fit a name line and the buttons beside the level lines, which keep their minimum width. Where that
        // leaves a button narrower than a touch target, the levels share one line and the buttons go under it,
        // across the text column.
        const int button = px(touch ? TARGET : ACTION_HEIGHT), line = px(LINE);
        const int text = list.width() - px(BAR) - gap - 3 * pad - px(TILE);
        action_width = static_cast<int16_t>(std::clamp<int>(text - px(MIN_TEXT) - gap, 0, 2 * px(ACTION_WIDTH) + gap));
        stacked = (action_width - gap) / 2 < px(TARGET);
        if (stacked)
            action_width = static_cast<int16_t>(text);
        header_height = static_cast<int16_t>(stacked ? 2 * pad + 2 * line + gap + button :
            std::max<int>(px(CARD), 2 * pad + line + gap + button));
        stale = true;
        place_cards();
    }

    void UISkillbook::place_grid(const Rectangle<int16_t>& area)
    {
        // Three rows of four in quickslot order, as large as the area allows, centred.
        constexpr int COLUMNS = 4, ROWS = static_cast<int>(CELLS) / COLUMNS;
        const int gap = px(CELL_GAP);
        const int size = std::max(0, std::min((area.width() - (COLUMNS - 1) * gap) / COLUMNS,
            (area.height() - (ROWS - 1) * gap) / ROWS));
        const int left = area.l() + (area.width() - COLUMNS * size - (COLUMNS - 1) * gap) / 2;
        const int top = area.t() + (area.height() - ROWS * size - (ROWS - 1) * gap) / 2;
        for (size_t cell = 0; cell < CELLS; ++cell)
        {
            const int x = left + static_cast<int>(cell) % COLUMNS * (size + gap);
            const int y = top + static_cast<int>(cell) / COLUMNS * (size + gap);
            cells[cell] = make_rect(x, x + size, y, y + size);
        }
        shown = CELLS;
        attack = dots = {};
    }

    bool UISkillbook::place_arc(const Rectangle<int16_t>& area)
    {
        // The touch HUD's attack button and skill arc, scaled uniformly and centred above the page dots' target.
        const auto hud = UnifiedHudLayout::compute(Constants::usable_ui(), Constants::ui_per_css(), true);
        if (hud.skill_count == 0)
            return false;
        dots = make_rect(area.l(), area.r(), area.b() - px(TARGET), area.b());
        const auto room = make_rect(area.l(), area.r(), area.t(), dots.t() - px(GAP));
        int l = hud.attack.l(), r = hud.attack.r(), t = hud.attack.t(), b = hud.attack.b();
        for (size_t cell = 0; cell < hud.skill_count; ++cell)
        {
            const auto& box = hud.skills[cell];
            l = std::min<int>(l, box.l());
            r = std::max<int>(r, box.r());
            t = std::min<int>(t, box.t());
            b = std::max<int>(b, box.b());
        }
        const double scale = std::min(static_cast<double>(room.width()) / (r - l),
            static_cast<double>(room.height()) / (b - t));
        const int x0 = room.l() + (room.width() - static_cast<int>((r - l) * scale)) / 2;
        const int y0 = room.t() + (room.height() - static_cast<int>((b - t) * scale)) / 2;
        // Each square keeps its centre's place and its size, scaled.
        const auto map = [&](const Rect& box) {
            const int size = static_cast<int>(box.width() * scale);
            const int x = x0 + static_cast<int>(std::lround((box.get_horizontal().center() - l) * scale)) - size / 2;
            const int y = y0 + static_cast<int>(std::lround((box.get_vertical().center() - t) * scale)) - size / 2;
            return make_rect(x, x + size, y, y + size);
        };
        attack = map(hud.attack);
        shown = hud.skill_count;
        for (size_t cell = 0; cell < CELLS; ++cell)
            cells[cell] = cell < shown ? map(hud.skills[cell]) : Rect();
        return true;
    }

    int16_t UISkillbook::card_height(size_t index) const
    {
        const int expanded = static_cast<int>(index) == selection ? detail.height : 0;
        return static_cast<int16_t>(std::min<int>(header_height + expanded, list.height()));
    }

    void UISkillbook::place_cards()
    {
        const int gap = px(GAP), width = list.width() - px(BAR) - gap;
        // The scroll range ends where the last cards fill the list.
        size_t last_first = rows.size();
        for (int used = -gap; last_first > 0 && used + gap + card_height(last_first - 1) <= list.height(); --last_first)
            used += gap + card_height(last_first - 1);
        scroll.set_extent(rows.size(), rows.size() - last_first);

        cards.assign(rows.size(), {});
        int y = list.t();
        for (size_t index = scroll.first(); index < rows.size() && y + card_height(index) <= list.b(); ++index)
        {
            cards[index] = make_rect(list.l(), list.l() + width, y, y + card_height(index));
            y += card_height(index) + gap;
        }
        sync_buttons();
    }

    void UISkillbook::sync_buttons()
    {
        const int pad = px(PAD), gap = px(GAP), width = (action_width - gap) / 2;
        const int button = px(Constants::touch_first() ? TARGET : ACTION_HEIGHT);
        for (uint16_t slot = 0; slot < MAX_ROWS; ++slot)
        {
            auto& level = static_cast<PanelButton&>(*buttons.at(LEVEL0 + slot));
            auto& equip_button = static_cast<PanelButton&>(*buttons.at(EQUIP0 + slot));
            const size_t index = scroll.first() + slot;
            const bool shown = index < cards.size() && !cards[index].empty();
            level.set_active(shown);
            equip_button.set_active(shown && !rows[index].passive);
            if (!shown)
                continue;

            // Bottom right of the card's top part: Equip, then Level Up.
            const auto& card = cards[index];
            const int bottom = card.t() + header_height - pad, right = card.r() - pad;
            place_button(LEVEL0 + slot, make_rect(right - width, right, bottom - button, bottom));
            place_button(EQUIP0 + slot, make_rect(right - 2 * width - gap, right - width - gap, bottom - button, bottom));
            const Row& row = rows[index];
            level.set_label(skillbook.get_level(row.id) >= max_level(row) ? "Max" : "Level Up");
            level.set_enabled(can_raise(row));
            equip_button.set_enabled(usable(row));
        }
    }

    void UISkillbook::select_card(int index)
    {
        selection = index >= 0 && index < static_cast<int>(rows.size()) ? index : -1;
        build_detail();
        place_cards();
        // Scroll the expanded card fully into view.
        while (selection >= 0 && cards[selection].empty())
        {
            const size_t before = scroll.first();
            scroll.scroll(1);
            if (scroll.first() == before) break;
            place_cards();
        }
    }

    void UISkillbook::tab_changed(size_t tab)
    {
        if (tab > job.get_level())
        {
            select_tab(shown_tab);
            return;
        }
        shown_tab = tab;
        scroll.reset();
        selection = -1;
        stale = true;
        message.change_text("");
        clear_tooltip();
        update_sp_label();
    }

    void UISkillbook::show_passive(bool value)
    {
        if (value == passive)
            return;
        passive = value;
        static_cast<PanelButton&>(*buttons.at(TAB_ACTIVE)).set_selected(!passive);
        static_cast<PanelButton&>(*buttons.at(TAB_PASSIVE)).set_selected(passive);
        scroll.reset();
        selection = -1;
        stale = true;
        message.change_text("");
        clear_tooltip();
    }

    Rectangle<int16_t> UISkillbook::cell_bounds(size_t cell) const
    {
        return cell < shown ? cells[cell] : Rect();
    }

    Rectangle<int16_t> UISkillbook::unbind_bounds(size_t cell) const
    {
        const int slot = cell_slot(cell);
        if (slot < 0 || cell_bounds(cell).empty() || quickslots.mapping(slot).type == KeyType::NONE)
            return {};
        const auto mark = badge(cells[cell]);
        const int size = std::max<int>(mark.width(), px(Constants::touch_first() ? TARGET : BADGE_TARGET));
        const int x = mark.get_horizontal().center() - size / 2, y = mark.get_vertical().center() - size / 2;
        return make_rect(x, x + size, y, y + size);
    }

    Rectangle<int16_t> UISkillbook::card_bounds(size_t index) const
    {
        return index < cards.size() ? cards[index] : Rect();
    }

    Rectangle<int16_t> UISkillbook::icon_bounds(size_t index) const
    {
        const auto card = card_bounds(index);
        if (card.empty()) return {};
        const int tile = px(TILE), top = card.t() + (header_height - tile) / 2;
        return make_rect(card.l() + px(PAD), card.l() + px(PAD) + tile, top, top + tile);
    }

    int UISkillbook::card_at(Point<int16_t> cursorpos) const
    {
        for (size_t index = 0; index < cards.size(); ++index)
            if (cards[index].contains(cursorpos))
                return static_cast<int>(index);
        return -1;
    }

    bool UISkillbook::equipped(int32_t skill_id) const
    {
        for (size_t slot = 0; slot < quickslots.size(); ++slot)
            if (quickslots.mapping(slot) == Keyboard::Mapping{ KeyType::SKILL, skill_id })
                return true;
        return false;
    }

    void UISkillbook::draw_content(float) const
    {
        draw_text_in(message, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);

        // Middle well: the cells, and on touch the attack outline and the page dots on a dark pill.
        UIStyle::draw_rounded(well, UIStyle::CARD_RADIUS, UIStyle::WELL);
        if (!attack.empty())
        {
            UIStyle::draw_ring(attack, px(2), UIStyle::TEXT_MUTED);
            UIIcons::draw_glyph(*binding_glyph({KeyType::ACTION, KeyAction::ATTACK}), attack, UIStyle::TEXT_MUTED);
        }
        for (size_t cell = 0; cell < shown; ++cell)
            draw_cell(cell, !attack.empty());
        if (!dots.empty())
        {
            const int dot = px(DOT), width = (2 * static_cast<int>(pages.page_count()) + 1) * dot;
            const int left = dots.get_horizontal().center() - width / 2, top = dots.get_vertical().center() - dot;
            UIStyle::draw_rounded(make_rect(left, left + width, top, top + 2 * dot), dot, UIStyle::HUD_FILL);
            pages.draw_dots(make_rect(left, left + width, top + dot / 2, top + dot / 2 + 1), static_cast<int16_t>(dot));
        }
        const int pad = px(PAD);
        UIStyle::draw_rounded(sp_box, UIStyle::CARD_RADIUS, UIStyle::CARD);
        draw_text_in(sp_label, inset(sp_box, pad), Text::LEFT, UIStyle::TEXT);
        draw_text_in(sp_value, inset(sp_box, pad), Text::RIGHT, UIStyle::ORANGE);

        // Right: the tab strip over the cards.
        UIStyle::draw_rounded(strip, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(strip.l(), strip.r(), strip.b() - 1, strip.b()), 0, UIStyle::DIVIDER);
        for (size_t index = 0; index < cards.size(); ++index)
            if (!cards[index].empty())
                draw_card(index);
        if (rows.empty())
            draw_text_in(empty_label, list, Text::CENTER, UIStyle::TEXT_MUTED);
        scroll.draw();
    }

    void UISkillbook::draw_cell(size_t cell, bool round) const
    {
        // HUD_FILL like the HUD's cells: round on the arc, rounded squares in the grid.
        const auto& box = cells[cell];
        if (round)
        {
            UIStyle::draw_circle(box, UIStyle::HUD_FILL);
            UIStyle::draw_ring(box, px(2), UIStyle::TRACK);
        }
        else
            UIStyle::draw_rounded(box, UIStyle::CARD_RADIUS, UIStyle::HUD_FILL);
        const int slot = cell_slot(cell);
        if (slot < 0)
            return;

        // The icon, a binding glyph, or a plus; key chips on desktop (key names mean nothing on a phone); the badge.
        if (const auto* icon = quickslots.icon(slot))
        {
            const float share = round ? CELL_ICON_SHARE : TILE_ICON_PERCENT / 100.0f;
            const float scale = std::min(2.0f, box.width() * share / 32);
            const auto half = static_cast<int16_t>(16 * scale);
            icon->draw_scaled(Point<int16_t>(box.get_horizontal().center() - half, box.get_vertical().center() - half),
                scale);
        }
        else if (const auto glyph = binding_glyph(quickslots.mapping(slot)))
            UIIcons::draw_glyph(*glyph, box, Color::WHITE, true);
        else
            UIIcons::draw_glyph(UIIcons::Glyph::PLUS, box, PLUS_TINT);
        if (!Constants::touch_first())
            draw_key_chip(box, quickslots.key_label(slot), true);
        if (!unbind_bounds(cell).empty())
        {
            const auto mark = badge(box);
            UIStyle::draw_circle(mark, UIStyle::ORANGE);
            UIIcons::draw_glyph(UIIcons::Glyph::CLOSE, mark);
        }
    }

    void UISkillbook::draw_card(size_t index) const
    {
        const auto& card = cards[index];
        const Row& row = rows[index];
        const int pad = px(PAD), line = px(LINE);
        UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
            UIStyle::DIVIDER);
        UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);

        const auto tile = icon_bounds(index);
        UIStyle::draw_rounded(tile, UIStyle::SLOT_RADIUS, UIStyle::SLOT);
        draw_icon(row.icon, tile, tile.width() * TILE_ICON_PERCENT / 100);

        // Name and the Equipped pill on top; the levels at the bottom of the top part beside the buttons or, stacked,
        // on one line above them.
        const int left = tile.r() + pad, right = card.r() - pad, bottom = card.t() + header_height - pad;
        draw_text_in(row.name, make_rect(left, right, card.t() + pad, card.t() + pad + line), Text::LEFT, UIStyle::TEXT);
        if (equipped(row.id))
        {
            const int width = equipped_label.width() + 2 * px(PILL_PADDING);
            const auto pill = make_rect(right - width, right, card.t() + pad, card.t() + pad + line);
            UIStyle::draw_rounded(pill, pill.height() / 2, PILL);
            draw_text_in(equipped_label, pill, Text::CENTER);
        }
        if (stacked)
        {
            const auto levels = make_rect(left, right, card.t() + pad + line, card.t() + pad + 2 * line);
            draw_text_in(row.level, levels, Text::LEFT, UIStyle::ORANGE);
            draw_text_in(row.max, levels, Text::RIGHT, UIStyle::TEXT);
        }
        else
        {
            draw_text_in(row.level, make_rect(left, right, bottom - 2 * line, bottom - line), Text::LEFT,
                UIStyle::ORANGE);
            draw_text_in(row.max, make_rect(left, right, bottom - line, bottom), Text::LEFT, UIStyle::TEXT);
        }

        if (static_cast<int>(index) == selection)
            draw_detail(make_rect(card.l(), card.r(), card.t() + header_height, card.b()));
    }

    void UISkillbook::draw_detail(const Rectangle<int16_t>& area) const
    {
        if (area.empty()) return;
        // A WELL panel with square top corners under the card's top part.
        UIStyle::draw_rounded(area, UIStyle::CARD_RADIUS, UIStyle::WELL);
        UIStyle::draw_rounded(make_rect(area.l(), area.r(), area.t(), area.t() + UIStyle::CARD_RADIUS), 0, UIStyle::WELL);

        const int pad = px(PAD), gap = px(GAP), line = px(LINE);
        const auto inner = inset(area, pad);
        int y = inner.t();
        // Rows that would cross the panel's bottom are left out.
        const auto fits = [&](int height) { return y + height <= inner.b(); };
        if (fits(detail.description.height()))
            draw_text_in(detail.description, make_rect(inner.l(), inner.r(), y, y + line), Text::LEFT, DESCRIPTION);
        y += detail.description.height() + gap;

        // Label | current | arrow and next level in ORANGE.
        const int now_x = inner.l() + inner.width() * 52 / 100, arrow_x = inner.l() + inner.width() * 74 / 100;
        const int arrow = px(ARROW);
        for (const auto& [label, now, next] : detail.stats)
        {
            if (!fits(line)) return;
            draw_text_in(label, make_rect(inner.l(), now_x, y, y + line), Text::LEFT, UIStyle::TEXT);
            draw_text_in(now, make_rect(now_x, arrow_x, y, y + line), Text::LEFT, UIStyle::TEXT);
            if (!next.empty())
            {
                const int top = y + (line - arrow) / 2;
                UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_RIGHT, make_rect(arrow_x, arrow_x + arrow, top, top + arrow),
                    UIStyle::ORANGE);
                draw_text_in(next, make_rect(arrow_x + arrow + gap, inner.r(), y, y + line), Text::LEFT, UIStyle::ORANGE);
            }
            y += line;
        }
        for (const auto& [text, color] : detail.levels)
        {
            y += gap;
            if (!fits(text.height())) return;
            draw_text_in(text, make_rect(inner.l(), inner.r(), y, y + line), Text::LEFT, color);
            y += text.height();
        }
    }

    UIElement::CursorResult UISkillbook::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (CursorResult result = UIPanel::send_window_cursor(down, cursorpos))
        {
            clear_tooltip();
            return result;
        }

        if (scroll.cursor(cursorpos, down))
        {
            clear_tooltip();
            place_cards();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }

        // A press on the page dots turns the page once.
        if (dots.contains(cursorpos))
        {
            clear_tooltip();
            if (down && UI::get().get_cursor_press_id() != page_press)
            {
                page_press = UI::get().get_cursor_press_id();
                pages.step(quickslots, 1);
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }

        for (size_t cell = 0; cell < shown; ++cell)
            if (unbind_bounds(cell).contains(cursorpos))
            {
                clear_tooltip();
                if (down)
                    UIKeyConfig::assign_quickslot_mapping(quickslots.key(cell_slot(cell)), {});
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }

        const int index = card_at(cursorpos);
        if (index < 0)
        {
            clear_tooltip();
            return {};
        }

        const Row& row = rows[index];
        show_skill(row.id);
        const auto tile = icon_bounds(index);
        const bool grabbable = usable(row) && tile.contains(cursorpos);
        if (!down)
            return {grabbable ? Cursor::CANGRAB : Cursor::CANCLICK, true};

        // A held press acts once: a usable skill's tile starts a drag, the rest of the card expands or collapses it.
        const uint64_t press = UI::get().get_cursor_press_id();
        if (grabbable && press != drag_press)
        {
            drag_press = press;
            // The dragged icon keeps its native 32 px size, centred where the tile shows it.
            row.drag_icon->start_drag(cursorpos - Point<int16_t>(tile.get_horizontal().center() - 16,
                tile.get_vertical().center() - 16));
            UI::get().drag_icon(row.drag_icon.get());
        }
        else if (!grabbable && press != card_press)
        {
            card_press = press;
            select_card(index == selection ? -1 : index);
        }
        return {grabbable ? Cursor::GRABBING : Cursor::CLICKING, true};
    }

    bool UISkillbook::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            place_cards();
            return down;
        }
        clear_tooltip();
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UISkillbook::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        place_cards();
    }

    void UISkillbook::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        for (size_t cell = 0; cell < shown; ++cell)
            if (cell_slot(cell) >= 0 && cell_bounds(cell).contains(cursorpos))
                quickslots.bind(cell_slot(cell), icon.get_key_mapping());
    }

    void UISkillbook::doubleclick(Point<int16_t> cursorpos)
    {
        const int index = card_at(cursorpos);
        if (index >= 0 && skillbook.get_level(rows[index].id) > 0)
            UI::get().send_action(KeyType::SKILL, rows[index].id, true);
    }

    Button::State UISkillbook::button_pressed(uint16_t id)
    {
        if (id == TAB_ACTIVE || id == TAB_PASSIVE)
            show_passive(id == TAB_PASSIVE);
        else if (id >= EQUIP0)
            equip(scroll.first() + id - EQUIP0);
        else
            send_spup(scroll.first() + id - LEVEL0);
        return Button::NORMAL;
    }

    void UISkillbook::update_stat(Maplestat::Id stat, int16_t value)
    {
        switch (stat)
        {
        case Maplestat::JOB:
            change_job(value);
            break;
        case Maplestat::SP:
            change_sp(value);
            break;
        case Maplestat::LEVEL:
            update_sp_label();
            sync_buttons();
            break;
        default:
            return;
        }
    }

    void UISkillbook::update_skills(int32_t)
    {
        stale = true;
    }

    void UISkillbook::change_job(uint16_t id)
    {
        job.change_job(id);
        stale = true;
        // Locked tiers show the level they open at.
        for (size_t tier = Job::BEGINNER; tier <= Job::FOURTH; ++tier)
        {
            const bool open = tier <= job.get_level();
            set_tab_enabled(tier, open);
            set_tab_caption(tier, open ? "" : "Lv. " + std::to_string(TIER_LEVELS[tier]));
        }
        select_tab(job.get_level());
    }

    void UISkillbook::change_sp(int16_t value)
    {
        sp = value;
        update_sp_label();
        sync_buttons();
    }

    int16_t UISkillbook::get_beginner_sp() const
    {
        const int16_t level = stats.get_stat(Maplestat::LEVEL);
        const int16_t earned = std::clamp<int16_t>(level - 1, 0, 6);
        const int16_t spent = skillbook.get_level(SkillId::THREE_SNAILS) + skillbook.get_level(SkillId::HEAL) +
            skillbook.get_level(SkillId::FEATHER);
        return std::max<int16_t>(0, earned - spent);
    }

    int16_t UISkillbook::get_available_sp() const
    {
        return selected_tab() == Job::BEGINNER ? beginner_sp : sp;
    }

    void UISkillbook::update_sp_label()
    {
        beginner_sp = get_beginner_sp();
        sp_value.change_text(std::to_string(get_available_sp()));
    }

    int32_t UISkillbook::max_level(const Row& row) const
    {
        const int32_t masterlevel = skillbook.get_masterlevel(row.id);
        return masterlevel > 0 ? masterlevel : row.data_masterlevel;
    }

    bool UISkillbook::usable(const Row& row) const
    {
        return skillbook.get_level(row.id) > 0 && !row.passive;
    }

    bool UISkillbook::can_raise(const Row& row) const
    {
        if (get_available_sp() <= 0 || row.id == SkillId::ANGEL_BLESSING)
            return false;
        return skillbook.get_level(row.id) < max_level(row);
    }

    void UISkillbook::send_spup(size_t index)
    {
        if (index >= rows.size() || !can_raise(rows[index]))
            return;

        SpendSpPacket(rows[index].id).dispatch();
        UI::get().disable();
    }

    void UISkillbook::equip(size_t index)
    {
        if (index >= rows.size() || !usable(rows[index]))
            return;

        Keyboard& keyboard = UI::get().get_keyboard();
        const Keyboard::Mapping mapping{ KeyType::SKILL, rows[index].id };
        std::optional<uint8_t> free_key;
        for (uint8_t key : keyboard.get_quickslots())
        {
            const Keyboard::Mapping current = keyboard.get_maple_mapping(key);
            if (current == mapping)
            {
                message.change_text("Already on " + Keyboard::display_name(key));
                return;
            }
            if (!free_key && current.type == KeyType::NONE)
                free_key = key;
        }

        if (!free_key)
        {
            message.change_text("No free quickslot");
            return;
        }

        UIKeyConfig::assign_quickslot_mapping(*free_key, mapping);
        message.change_text(keyboard.get_maple_mapping(*free_key) == mapping ?
            "Equipped on " + Keyboard::display_name(*free_key) : "Cannot equip");
    }

    void UISkillbook::show_skill(int32_t skill_id)
    {
        UI::get().show_skill(Tooltip::SKILLBOOK, skill_id, skillbook.get_level(skill_id),
            skillbook.get_masterlevel(skill_id), skillbook.get_expiration(skill_id));
    }

    void UISkillbook::clear_tooltip()
    {
        UI::get().clear_tooltip(Tooltip::SKILLBOOK);
    }
}
