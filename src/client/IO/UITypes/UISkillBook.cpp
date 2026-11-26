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
#include "../Components/ActionButton.h"
#include "../Components/UIStyle.h"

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
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double ROW_PITCH = 52;
        constexpr double ROW_BOX = 48;
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double INSET = 6;
        constexpr double ICON = 32;
        constexpr double ASSIGN_WIDTH = 88;
        constexpr double SCROLL_WIDTH = 44;
        constexpr double THUMB_WIDTH = 8;
        constexpr double THUMB_MIN = 24;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        // Shows full, or as much of it as fits limit followed by "...".
        void fit(Text& text, const std::string& full, int16_t limit)
        {
            std::string shown = full;
            text.change_text(shown);
            while (text.width() > limit && shown.size() > 1)
            {
                shown.pop_back();
                text.change_text(shown + "...");
            }
        }

        Point<int16_t> icon_topleft(const Rectangle<int16_t>& cell)
        {
            return {static_cast<int16_t>(cell.l() + (cell.width() - px(ICON)) / 2),
                static_cast<int16_t>(cell.t() + (cell.height() - px(ICON)) / 2)};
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

    UISkillbook::Row::Row(int32_t skill_id) : id(skill_id),
        name(Text::A12M, Text::LEFT, Text::SLATE), level(Text::A11M, Text::RIGHT, Text::ACCENT),
        desc(Text::A11M, Text::LEFT, Text::MUTED)
    {
        const SkillData& data = SkillData::get(id);
        passive = data.is_passive();
        data_masterlevel = data.get_masterlevel();
        full_name = data.get_name();
        full_desc = data.get_desc().substr(0, data.get_desc().find_first_of("\r\n"));
        normal = data.get_icon(SkillData::NORMAL);
        disabled = data.get_icon(SkillData::DISABLED);
        drag_icon = std::make_unique<Icon>(std::make_unique<SkillDragType>(id), normal, -1);
    }

    UISkillbook::UISkillbook(const CharStats& in_stats, const Skillbook& in_skillbook)
        : UIPanel("Skills", {"Beginner", "1st", "2nd", "3rd", "4th"}),
          stats(in_stats),
          skillbook(in_skillbook),
          sp_label(Text::A12M, Text::RIGHT, Text::ACCENT),
          message(Text::A11M, Text::RIGHT, Text::MUTED)
    {
        for (uint16_t slot = 0; slot < MAX_ROWS; ++slot)
        {
            buttons[SPUP0 + slot] = std::make_unique<ActionButton>(UIIcons::Glyph::PLUS, "");
            buttons[SPUP0 + slot]->set_active(false);
        }
        buttons[ASSIGN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Assign");
        buttons[ASSIGN]->set_active(false);

        change_job(stats.get_stat(Maplestat::JOB));
        change_sp(stats.get_stat(Maplestat::SP));
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UISkillbook::update()
    {
        UIPanel::update();
        if (stale)
            refresh();
    }

    void UISkillbook::close()
    {
        clear_tooltip();
        scrolling = false;
        UIPanel::close();
    }

    void UISkillbook::refresh()
    {
        stale = false;
        rows.clear();
        const auto joblevel = static_cast<Job::Level>(selected_tab());
        for (int32_t skill_id : JobData::get(job.get_subjob(joblevel)).get_skills())
        {
            const int32_t masterlevel = skillbook.get_masterlevel(skill_id);
            if (masterlevel == 0 && SkillData::get(skill_id).is_invisible())
                continue;

            auto& row = rows.emplace_back(skill_id);
            const int32_t max = masterlevel > 0 ? masterlevel : row.data_masterlevel;
            const std::string level = std::to_string(skillbook.get_level(skill_id));
            row.level.change_text(max > 0 ? level + "/" + std::to_string(max) : level);
        }
        offset = std::min(offset, max_offset());
        update_sp_label();
        layout_list();
        sync_buttons();
    }

    void UISkillbook::layout_content()
    {
        layout_list();
        sync_buttons();
    }

    void UISkillbook::layout_list()
    {
        const auto area = content();
        const int16_t pitch = px(ROW_PITCH);
        const size_t fitting = area.height() >= px(ROW_BOX) ? (area.height() - px(ROW_BOX)) / pitch + 1 : 0;
        const auto visible = static_cast<int16_t>(std::min<size_t>(MAX_ROWS, fitting));
        const bool needs_track = rows.size() > static_cast<size_t>(visible);
        const auto right = static_cast<int16_t>(area.r() - (needs_track ? px(SCROLL_WIDTH) + px(GAP) : 0));
        const auto bottom = static_cast<int16_t>(area.t() + visible * pitch);
        list = {area.l(), right, area.t(), bottom};
        track = needs_track ? Rectangle<int16_t>(static_cast<int16_t>(right + px(GAP)), area.r(), area.t(), bottom)
                            : Rectangle<int16_t>();

        // Name and description share the column between the icon and the buttons.
        text_left = static_cast<int16_t>(list.l() + px(INSET) + px(ICON) + px(GAP));
        const int16_t reserved = px(INSET) + px(TARGET) + px(GAP) + px(ASSIGN_WIDTH) + px(GAP);
        text_width = static_cast<int16_t>(std::max(0, list.r() - reserved - text_left));
        for (auto& row : rows)
        {
            fit(row.name, row.full_name, static_cast<int16_t>(text_width - row.level.width() - px(GAP)));
            fit(row.desc, row.full_desc, text_width);
        }
    }

    void UISkillbook::sync_buttons()
    {
        const auto relative = [this](Rectangle<int16_t> screen) {
            return Rectangle<int16_t>(screen.getlt() - position, screen.getrb() - position);
        };
        const int16_t target = px(TARGET);
        const int16_t margin = px(INSET) / 2;
        Rectangle<int16_t> assign_area;
        bool assign_visible = false;
        for (size_t slot = 0; slot < MAX_ROWS; ++slot)
        {
            auto& button = static_cast<PanelButton&>(*buttons.at(SPUP0 + slot));
            const size_t index = offset + slot;
            const bool shown = slot < visible_count() && index < rows.size();
            button.set_active(shown);
            if (!shown)
                continue;

            const auto box = row_rect(slot);
            const auto left = static_cast<int16_t>(box.r() - margin - target);
            const auto top = static_cast<int16_t>(box.t() + (box.height() - target) / 2);
            button.set_area(relative({left, static_cast<int16_t>(left + target), top, static_cast<int16_t>(top + target)}));
            button.set_state(can_raise(rows[index]) ? Button::NORMAL : Button::DISABLED);

            if (rows[index].id == selected_id && usable(rows[index]))
            {
                const auto assign_left = static_cast<int16_t>(left - px(GAP) - px(ASSIGN_WIDTH));
                assign_area = relative({assign_left, static_cast<int16_t>(assign_left + px(ASSIGN_WIDTH)), top,
                    static_cast<int16_t>(top + target)});
                assign_visible = true;
            }
        }
        auto& assign = static_cast<PanelButton&>(*buttons.at(ASSIGN));
        assign.set_active(assign_visible);
        assign.set_area(assign_area);
    }

    void UISkillbook::tab_changed(size_t tab)
    {
        if (tab > job.get_level())
        {
            select_tab(shown_tab);
            return;
        }
        shown_tab = tab;
        offset = 0;
        scrolling = false;
        stale = true;
        message.change_text("");
        clear_tooltip();
        update_sp_label();
    }

    void UISkillbook::draw_content(float) const
    {
        for (size_t slot = 0; slot < visible_count() && offset + slot < rows.size(); ++slot)
        {
            const Row& row = rows[offset + slot];
            const auto box = row_rect(slot);
            UIStyle::draw_rounded(box, UIStyle::CARD_RADIUS, UIStyle::CARD);
            if (row.id == selected_id) UIStyle::draw_outline(box, UIStyle::CARD_RADIUS, 2, UIStyle::ORANGE);

            const Texture& art = row.normal;
            const float scale = static_cast<float>(px(ICON)) / std::max<int16_t>(1, art.get_dimensions().x());
            const auto origin = art.get_origin();
            const Point<int16_t> anchor = icon_topleft(icon_rect(slot)) +
                Point<int16_t>(static_cast<int16_t>(std::lround(origin.x() * scale)),
                    static_cast<int16_t>(std::lround(origin.y() * scale)));
            if (skillbook.get_level(row.id) > 0)
                row.drag_icon->draw_scaled(anchor, scale);
            else
                row.disabled.draw({anchor, scale, scale});

            const auto top = static_cast<int16_t>(box.t() + px(INSET));
            row.name.draw({text_left, top});
            row.level.draw({static_cast<int16_t>(text_left + text_width), top});
            row.desc.draw({text_left, static_cast<int16_t>(top + row.name.height() + px(2))});
        }

        if (scrollable())
        {
            const auto groove_left = static_cast<int16_t>(track.get_horizontal().center() - px(THUMB_WIDTH) / 2);
            const Rectangle<int16_t> groove(groove_left, static_cast<int16_t>(groove_left + px(THUMB_WIDTH)),
                track.t(), track.b());
            UIStyle::draw_rounded(groove, px(THUMB_WIDTH) / 2, UIStyle::DIVIDER);
            UIStyle::draw_rounded(thumb_rect(), px(THUMB_WIDTH) / 2, UIStyle::TEXT_MUTED);
        }

        // Remaining SP and the last Assign result sit in the header, left of the close button.
        const auto right = static_cast<int16_t>(position.x() + dimension.x() - px(INSET) / 2 - px(TARGET) - px(GAP));
        const auto header = static_cast<int16_t>(px(TARGET) + px(GAP));
        sp_label.draw({right, static_cast<int16_t>(position.y() + (header - sp_label.height()) / 2)});
        message.draw({static_cast<int16_t>(right - sp_label.width() - px(GAP)),
            static_cast<int16_t>(position.y() + (header - message.height()) / 2)});
    }

    UIElement::CursorResult UISkillbook::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scrolling)
        {
            scroll_to_cursor(cursorpos.y());
            scrolling = down;
            return { down ? Cursor::CLICKING : Cursor::IDLE, true };
        }

        if (CursorResult result = UIPanel::send_window_cursor(down, cursorpos))
        {
            clear_tooltip();
            return result;
        }

        if (scrollable() && track.contains(cursorpos))
        {
            clear_tooltip();
            if (down)
            {
                scrolling = true;
                scroll_to_cursor(cursorpos.y());
            }
            return { down ? Cursor::CLICKING : Cursor::CANGRAB, true };
        }

        const int slot = row_at(cursorpos);
        if (slot < 0)
        {
            clear_tooltip();
            return {};
        }

        const Row& row = rows[offset + slot];
        show_skill(row.id);
        const bool grabbable = usable(row) && icon_rect(slot).contains(cursorpos);
        if (!down)
            return { grabbable ? Cursor::CANGRAB : Cursor::IDLE, true };

        select(row);
        if (!grabbable)
            return { Cursor::CLICKING, true };

        // A held press must start the drag once.
        const uint64_t press = UI::get().get_cursor_press_id();
        if (press != drag_press)
        {
            drag_press = press;
            const float scale = static_cast<float>(px(ICON)) / std::max<int16_t>(1, row.normal.get_dimensions().x());
            const auto grab = cursorpos - icon_topleft(icon_rect(slot));
            row.drag_icon->start_drag({static_cast<int16_t>(std::lround(grab.x() / scale)),
                static_cast<int16_t>(std::lround(grab.y() / scale))});
            UI::get().drag_icon(row.drag_icon.get());
        }
        return { Cursor::GRABBING, true };
    }

    bool UISkillbook::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scrolling)
        {
            send_window_cursor(down, cursorpos);
            return down;
        }
        clear_tooltip();
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UISkillbook::send_scroll(double yoffset)
    {
        if (yoffset > 0 && offset > 0)
            scroll_to(offset - 1);
        else if (yoffset < 0)
            scroll_to(offset + 1);
    }

    void UISkillbook::doubleclick(Point<int16_t> cursorpos)
    {
        const int slot = row_at(cursorpos);
        if (slot >= 0 && skillbook.get_level(rows[offset + slot].id) > 0)
            UI::get().send_action(KeyType::SKILL, rows[offset + slot].id, true);
    }

    Button::State UISkillbook::button_pressed(uint16_t id)
    {
        if (id == ASSIGN)
            assign_selected();
        else if (id >= SPUP0 && id < SPUP0 + MAX_ROWS)
            send_spup(offset + id - SPUP0);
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
        sp_label.change_text("SP: " + std::to_string(get_available_sp()));
    }

    bool UISkillbook::usable(const Row& row) const
    {
        return skillbook.get_level(row.id) > 0 && !row.passive;
    }

    bool UISkillbook::can_raise(const Row& row) const
    {
        if (get_available_sp() <= 0 || row.id == SkillId::ANGEL_BLESSING)
            return false;

        const int32_t masterlevel = skillbook.get_masterlevel(row.id);
        return skillbook.get_level(row.id) < (masterlevel > 0 ? masterlevel : row.data_masterlevel);
    }

    void UISkillbook::send_spup(size_t index)
    {
        if (index >= rows.size() || !can_raise(rows[index]))
            return;

        SpendSpPacket(rows[index].id).dispatch();
        UI::get().disable();
    }

    void UISkillbook::assign_selected()
    {
        const Row* row = selected_row();
        if (!row || !usable(*row))
            return;

        Keyboard& keyboard = UI::get().get_keyboard();
        const Keyboard::Mapping mapping{ KeyType::SKILL, row->id };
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
            "Assigned to " + Keyboard::display_name(*free_key) : "Cannot assign");
    }

    void UISkillbook::select(const Row& row)
    {
        if (selected_id == row.id)
            return;
        selected_id = row.id;
        message.change_text("");
        sync_buttons();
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

    size_t UISkillbook::visible_count() const
    {
        return list.height() / px(ROW_PITCH);
    }

    size_t UISkillbook::max_offset() const
    {
        return rows.size() > visible_count() ? rows.size() - visible_count() : 0;
    }

    bool UISkillbook::scrollable() const
    {
        return rows.size() > visible_count();
    }

    void UISkillbook::scroll_to(size_t new_offset)
    {
        new_offset = std::min(new_offset, max_offset());
        if (new_offset == offset)
            return;
        offset = new_offset;
        clear_tooltip();
        sync_buttons();
    }

    void UISkillbook::scroll_to_cursor(int16_t y)
    {
        const auto thumb = thumb_rect();
        const int travel = track.height() - thumb.height();
        if (travel <= 0)
            return;
        const double fraction = std::clamp(static_cast<double>(y - track.t() - thumb.height() / 2) / travel, 0.0, 1.0);
        scroll_to(static_cast<size_t>(std::lround(fraction * max_offset())));
    }

    int UISkillbook::row_at(Point<int16_t> cursor) const
    {
        for (size_t slot = 0; slot < visible_count() && offset + slot < rows.size(); ++slot)
            if (row_rect(slot).contains(cursor))
                return static_cast<int>(slot);
        return -1;
    }

    Rectangle<int16_t> UISkillbook::row_rect(size_t slot) const
    {
        const auto top = static_cast<int16_t>(list.t() + slot * px(ROW_PITCH));
        return {list.l(), list.r(), top, static_cast<int16_t>(top + px(ROW_BOX))};
    }

    Rectangle<int16_t> UISkillbook::icon_rect(size_t slot) const
    {
        const auto box = row_rect(slot);
        return {box.l(), static_cast<int16_t>(box.l() + px(TARGET)), box.t(), box.b()};
    }

    Rectangle<int16_t> UISkillbook::thumb_rect() const
    {
        const int height = std::clamp<int>(track.height() * visible_count() / std::max<size_t>(1, rows.size()),
            std::min<int>(px(THUMB_MIN), track.height()), track.height());
        const size_t last = max_offset();
        const int top = track.t() + (last > 0 ? (track.height() - height) * offset / last : 0);
        const auto left = static_cast<int16_t>(track.get_horizontal().center() - px(THUMB_WIDTH) / 2);
        return {left, static_cast<int16_t>(left + px(THUMB_WIDTH)), static_cast<int16_t>(top),
            static_cast<int16_t>(top + height)};
    }

    const UISkillbook::Row* UISkillbook::selected_row() const
    {
        const auto found = std::find_if(rows.begin(), rows.end(), [this](const Row& row) { return row.id == selected_id; });
        return found == rows.end() ? nullptr : &*found;
    }
}
