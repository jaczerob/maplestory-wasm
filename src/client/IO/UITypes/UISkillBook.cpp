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

#include "../../Character/SkillId.h"
#include "../../Constants.h"
#include "../../Data/JobData.h"
#include "../../Data/SkillData.h"
#include "../../Net/Packets/PlayerPackets.h"

#include <algorithm>
#include <optional>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double PAD = 12;
        constexpr double GAP = 8;
        constexpr double TARGET = 44;
        constexpr double STRIP = 40;
        constexpr double CHIP = 28;
        constexpr double MAX_CELL = 80;
        constexpr double BADGE = 18;
        constexpr double BADGE_TARGET = 24;
        constexpr double MIN_BUTTON = 96;
        constexpr double BUTTON_PADDING = 6;
        // Share of a card's width the two buttons take before shrinking to their labels, so text keeps room.
        constexpr int ACTION_PERCENT = 30;
        constexpr int16_t ICON = 32;
        constexpr Color PLUS_TINT{0xFFFFFF99u};

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Unbind badge on a cell's top-right corner.
        Rect badge(const Rect& cell)
        {
            const int size = px(BADGE), x = cell.r() - size / 3, y = cell.t() + size / 3;
            return make_rect(x - size / 2, x - size / 2 + size, y - size / 2, y - size / 2 + size);
        }

        // First line of a skill description, without the "[Master Level : N]" line the card already shows.
        std::string summary(std::string desc)
        {
            for (const char* escape : {"\\n", "\\r"})
                for (size_t at = desc.find(escape); at != std::string::npos; at = desc.find(escape, at))
                    desc.replace(at, 2, "\n");
            for (size_t start = 0; start < desc.size();)
            {
                const size_t end = std::min(desc.find_first_of("\r\n", start), desc.size());
                const std::string line = desc.substr(start, end - start);
                if (!line.empty() && line.rfind("[Master Level", 0) != 0)
                    return line;
                start = end + 1;
            }
            return {};
        }

        Point<int16_t> centred_icon(const Rect& box)
        {
            return {static_cast<int16_t>(box.get_horizontal().center() - ICON / 2),
                static_cast<int16_t>(box.get_vertical().center() - ICON / 2)};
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

    UISkillbook::Row::Row(int32_t skill_id) : id(skill_id)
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
          sp_label(Text::A11B, Text::LEFT, Text::WHITE),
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
        for (auto& key : keys)
            key = Text(Text::A11B, Text::LEFT, Text::WHITE);

        change_job(stats.get_stat(Maplestat::JOB));
        change_sp(stats.get_stat(Maplestat::SP));
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UISkillbook::update()
    {
        UIPanel::update();
        quickslots.update();
        for (size_t cell = 0; cell < CELLS; ++cell)
        {
            const std::string name = cell < quickslots.size() ? Keyboard::display_name(quickslots.key(cell)) : "";
            if (keys[cell].get_text() != name) keys[cell].change_text(name);
        }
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
        std::vector<PanelList::Row> cards;
        std::array<size_t, 2> counts{};
        const auto joblevel = static_cast<Job::Level>(selected_tab());
        for (int32_t skill_id : JobData::get(job.get_subjob(joblevel)).get_skills())
        {
            const SkillData& data = SkillData::get(skill_id);
            if (skillbook.get_masterlevel(skill_id) == 0 && data.is_invisible())
                continue;
            ++counts[data.is_passive()];
            if (data.is_passive() != passive)
                continue;

            const auto& row = rows.emplace_back(skill_id);
            const int32_t level = skillbook.get_level(skill_id), max = max_level(row);
            cards.push_back({data.get_icon(level > 0 ? SkillData::NORMAL : SkillData::DISABLED), data.get_name(),
                "Lv. " + std::to_string(level), 0, max > 0 ? "Max Lv. " + std::to_string(max) : "",
                summary(data.get_desc())});
        }
        list.set_rows(cards);
        static_cast<PanelButton&>(*buttons.at(TAB_ACTIVE)).set_caption(std::to_string(counts[0]));
        static_cast<PanelButton&>(*buttons.at(TAB_PASSIVE)).set_caption(std::to_string(counts[1]));
        update_sp_label();
        sync_buttons();
    }

    void UISkillbook::layout_content()
    {
        const auto split = panes({34, 66});
        const auto& middle = split[0];
        right = split[1];
        const int pad = px(PAD), gap = px(GAP);

        // Middle: the twelve cells in four columns or three, whichever gives larger cells, over the Skill Points chip.
        const int chip = px(CHIP);
        const auto area = make_rect(middle.l() + pad, middle.r() - pad, middle.t() + pad, middle.b() - pad - chip - gap);
        int size = 0, columns = 4;
        for (int option : {4, 3})
        {
            const int lines = (static_cast<int>(CELLS) + option - 1) / option;
            const int fit = std::min({(area.width() - (option - 1) * gap) / option,
                (area.height() - (lines - 1) * gap) / lines, static_cast<int>(px(MAX_CELL))});
            if (fit > size)
            {
                size = fit;
                columns = option;
            }
        }
        const int lines = (static_cast<int>(CELLS) + columns - 1) / columns;
        const int left = area.l() + (area.width() - columns * size - (columns - 1) * gap) / 2;
        // Centring the cells in area centres them and the chip below them in the pane.
        const int top = area.t() + (area.height() - lines * size - (lines - 1) * gap) / 2;
        const int below = top + lines * size + lines * gap;
        sp_chip = make_rect(left, middle.r() - pad, below, below + chip);
        for (size_t cell = 0; cell < CELLS; ++cell)
        {
            const int x = left + static_cast<int>(cell) % columns * (size + gap);
            const int y = top + static_cast<int>(cell) / columns * (size + gap);
            cells[cell] = make_rect(x, x + size, y, y + size);
        }

        // Right: Active and Passive tabs over the skill cards.
        strip = make_rect(right.l(), right.r(), right.t(), right.t() + px(Constants::touch_first() ? TARGET : STRIP));
        const int middle_x = strip.get_horizontal().center();
        place_button(TAB_ACTIVE, make_rect(strip.l(), middle_x, strip.t(), strip.b()));
        place_button(TAB_PASSIVE, make_rect(middle_x, strip.r(), strip.t(), strip.b()));
        const auto cards = make_rect(right.l() + pad, right.r() - pad, strip.b() + pad, right.b() - pad);
        list.set_area(cards);
        // Full-size buttons where there is room; on narrow cards they shrink to their labels.
        const Text widest(Text::A12B, Text::LEFT, Text::WHITE, "Level Up");
        const int compact = 2 * (widest.width() + 2 * px(BUTTON_PADDING)) + gap;
        list.set_action_width(static_cast<int16_t>(std::min(2 * px(MIN_BUTTON) + gap,
            std::max(compact, cards.width() * ACTION_PERCENT / 100))));
        sync_buttons();
    }

    void UISkillbook::sync_buttons()
    {
        for (uint16_t slot = 0; slot < MAX_ROWS; ++slot)
        {
            auto& level = static_cast<PanelButton&>(*buttons.at(LEVEL0 + slot));
            auto& equip_button = static_cast<PanelButton&>(*buttons.at(EQUIP0 + slot));
            const size_t index = list.first() + slot;
            const bool shown = slot < list.visible() && index < rows.size();
            level.set_active(shown);
            equip_button.set_active(shown && !rows[index].passive);
            if (!shown)
                continue;

            const auto action = list.action_bounds(index);
            PanelButton::place_row({&level, &equip_button}, {action.getlt() - position, action.getrb() - position}, true);
            const Row& row = rows[index];
            level.set_label(skillbook.get_level(row.id) >= max_level(row) ? "Max" : "Level Up");
            level.set_enabled(can_raise(row));
            equip_button.set_enabled(usable(row));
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
        list.reset();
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
        list.reset();
        stale = true;
        message.change_text("");
        clear_tooltip();
    }

    Rectangle<int16_t> UISkillbook::cell_bounds(size_t cell) const
    {
        return cell < std::min(CELLS, quickslots.size()) ? cells[cell] : Rect();
    }

    Rectangle<int16_t> UISkillbook::unbind_bounds(size_t cell) const
    {
        if (cell_bounds(cell).empty() || quickslots.mapping(cell).type == KeyType::NONE)
            return {};
        const auto mark = badge(cells[cell]);
        const int size = std::max<int>(mark.width(), px(Constants::touch_first() ? TARGET : BADGE_TARGET));
        const int x = mark.get_horizontal().center() - size / 2, y = mark.get_vertical().center() - size / 2;
        return make_rect(x, x + size, y, y + size);
    }

    Rectangle<int16_t> UISkillbook::icon_bounds(size_t index) const
    {
        const auto card = list.row_bounds(index);
        return make_rect(card.l(), card.l() + card.height(), card.t(), card.b());
    }

    void UISkillbook::draw_content(float) const
    {
        draw_text_in(message, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);

        // Quickslot cells: icon or a plus, the key chip at the top left, and an unbind badge when bound.
        for (size_t cell = 0; cell < CELLS; ++cell)
        {
            const auto box = cell_bounds(cell);
            if (box.empty()) continue;
            UIStyle::draw_circle(box, UIStyle::HUD_FILL);
            if (const auto* icon = quickslots.icon(cell))
                icon->draw(centred_icon(box));
            else if (const auto glyph = binding_glyph(quickslots.mapping(cell)))
                UIIcons::draw_glyph(*glyph, box);
            else
                UIIcons::draw_glyph(UIIcons::Glyph::PLUS, box, PLUS_TINT);
            // Key names mean nothing on a phone.
            if (!Constants::touch_first())
                draw_key_chip(box, keys[cell], true);
            if (!unbind_bounds(cell).empty())
            {
                const auto mark = badge(box);
                UIStyle::draw_circle(mark, UIStyle::ORANGE);
                UIIcons::draw_glyph(UIIcons::Glyph::CLOSE, mark);
            }
        }
        const int chip_top = sp_chip.get_vertical().center() - px(CHIP) / 2;
        draw_chip(make_rect(sp_chip.l(), sp_chip.l() + chip_width(sp_label, false), chip_top, chip_top + px(CHIP)),
            sp_label);

        const auto screen = Constants::screen_ui();
        UIStyle::draw_rounded(make_rect(strip.l(), screen.r(), strip.t(), strip.b()), 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(strip.l(), screen.r(), strip.b() - 1, strip.b()), 0, UIStyle::DIVIDER);
        list.draw();
    }

    UIElement::CursorResult UISkillbook::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (CursorResult result = UIPanel::send_window_cursor(down, cursorpos))
        {
            clear_tooltip();
            return result;
        }

        if (list.cursor(cursorpos, down))
        {
            clear_tooltip();
            sync_buttons();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }

        for (size_t cell = 0; cell < CELLS; ++cell)
            if (unbind_bounds(cell).contains(cursorpos))
            {
                clear_tooltip();
                if (down)
                    UIKeyConfig::assign_quickslot_mapping(quickslots.key(cell), {});
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }

        const int index = list.row_at(cursorpos);
        if (index < 0)
        {
            clear_tooltip();
            return {};
        }

        const Row& row = rows[index];
        show_skill(row.id);
        const auto well = icon_bounds(index);
        const bool grabbable = usable(row) && well.contains(cursorpos);
        if (!down)
            return {grabbable ? Cursor::CANGRAB : Cursor::IDLE, true};
        if (!grabbable)
            return {Cursor::CLICKING, true};

        // A held press must start the drag once.
        const uint64_t press = UI::get().get_cursor_press_id();
        if (press != drag_press)
        {
            drag_press = press;
            row.drag_icon->start_drag(cursorpos - centred_icon(well));
            UI::get().drag_icon(row.drag_icon.get());
        }
        return {Cursor::GRABBING, true};
    }

    bool UISkillbook::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (list.cursor(cursorpos, down))
        {
            sync_buttons();
            return down;
        }
        clear_tooltip();
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UISkillbook::send_scroll(double yoffset)
    {
        list.scroll_wheel(yoffset);
        sync_buttons();
    }

    void UISkillbook::send_icon(const Icon& icon, Point<int16_t> cursorpos)
    {
        for (size_t cell = 0; cell < CELLS; ++cell)
            if (cell_bounds(cell).contains(cursorpos))
                quickslots.bind(cell, icon.get_key_mapping());
    }

    void UISkillbook::doubleclick(Point<int16_t> cursorpos)
    {
        const int index = list.row_at(cursorpos);
        if (index >= 0 && skillbook.get_level(rows[index].id) > 0)
            UI::get().send_action(KeyType::SKILL, rows[index].id, true);
    }

    Button::State UISkillbook::button_pressed(uint16_t id)
    {
        if (id == TAB_ACTIVE || id == TAB_PASSIVE)
            show_passive(id == TAB_PASSIVE);
        else if (id >= EQUIP0)
            equip(list.first() + id - EQUIP0);
        else
            send_spup(list.first() + id - LEVEL0);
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
        for (size_t tier = Job::BEGINNER; tier <= Job::FOURTH; ++tier)
            set_tab_enabled(tier, tier <= job.get_level());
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
        sp_label.change_text("Skill Points " + std::to_string(get_available_sp()));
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
