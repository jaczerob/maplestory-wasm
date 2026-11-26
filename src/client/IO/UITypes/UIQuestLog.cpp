#include "UIQuestLog.h"

#include "UIQuestTracker.h"
#include "UINotice.h"
#include "../UI.h"
#include "../Components/ActionButton.h"
#include "../Components/QuestText.h"
#include "../Components/TextFit.h"
#include "../../Character/CharStats.h"
#include "../../Character/Inventory/Inventory.h"
#include "../../Constants.h"
#include "../../Data/QuestData.h"
#include "../../Net/Packets/QuestPackets.h"
#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <algorithm>
#include <map>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double ROW = 44;
        constexpr double GAP = 8;
        constexpr double PAD = 6;
        constexpr double ICON = 24;
        constexpr double BUTTON_WIDTH = 48;
        constexpr double BAR = 10;
        constexpr double TOUCH_BAR = 20;
        constexpr double MIN_TEXT = 40;
        constexpr double SIDE_BY_SIDE = 420;
        constexpr double LIST_MIN = 160;
        constexpr double LIST_MAX = 240;
        constexpr double SCROLL_STEP = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rectangle<int16_t> rect(int16_t left, int16_t right, int16_t top, int16_t bottom)
        {
            return {left, std::max(left, right), top, std::max(top, bottom)};
        }

        const char* empty_message(size_t tab)
        {
            switch (tab)
            {
            case 0: return "No quests are available.";
            case 1: return "No quests in progress.";
            default: return "No completed quests.";
            }
        }
    }

    UIQuestLog::UIQuestLog(const CharStats& in_stats, const Inventory& in_inventory, const Questlog& in_questlog)
        : UIPanel("Quests", {"Available", "In Progress", "Completed"}),
          stats(in_stats), inventory(in_inventory), questlog(in_questlog)
    {
        buttons[BT_TRACK] = std::make_unique<ActionButton>(UIIcons::Glyph::PLUS, "Track");
        buttons[BT_FORFEIT] = std::make_unique<ActionButton>(UIIcons::Glyph::CLOSE, "Forfeit");
        select_tab(TAB_IN_PROGRESS);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIQuestLog::load_art()
    {
        const auto art = nl::nx::ui["UIWindow.img"]["Quest"];
        icons[ICON_AVAILABLE] = Texture(art["icon0"]);
        icons[ICON_PROGRESS] = Texture(art["icon2"]["0"]);
        icons[ICON_READY] = Texture(art["icon3"]["0"]);
        icons[ICON_DONE] = Texture(art["icon4"]);
    }

    void UIQuestLog::update()
    {
        UIPanel::update();
        if (stale) rebuild();
    }

    void UIQuestLog::refresh()
    {
        stale = true;
    }

    void UIQuestLog::show_quest(int16_t qid)
    {
        select_tab(questlog.is_active(qid) ? TAB_IN_PROGRESS : questlog.is_completed(qid) ? TAB_COMPLETED : TAB_AVAILABLE);
        pending = qid;
        stale = true;
        if (!active) toggle_active();
    }

    void UIQuestLog::tab_changed(size_t)
    {
        selected = -1;
        list_scroll.reset();
        detail_scroll.reset();
        stale = true;
    }

    void UIQuestLog::rebuild()
    {
        stale = false;
        rebuild_entries();
        const bool reveal = std::find(entries.begin(), entries.end(), pending) != entries.end();
        if (reveal)
        {
            selected = pending;
            collapsed.erase(QuestText::category(pending));
            detail_scroll.reset();
        }
        pending = -1;
        if (std::find(entries.begin(), entries.end(), selected) == entries.end())
            selected = -1;
        build_rows();
        build_detail();
        update_extents();
        if (reveal)
            for (size_t i = 0; i < rows.size(); ++i)
                if (rows[i].qid == selected)
                    list_scroll.scroll(static_cast<int>(i) - static_cast<int>(list_scroll.first()));
    }

    void UIQuestLog::rebuild_entries()
    {
        std::set<int16_t> ids;
        if (selected_tab() == TAB_IN_PROGRESS)
        {
            for (const auto& entry : questlog.get_started()) ids.insert(entry.first);
            for (const auto& entry : questlog.get_in_progress()) ids.insert(entry.first);
        }
        else if (selected_tab() == TAB_COMPLETED)
        {
            for (const auto& entry : questlog.get_completed()) ids.insert(entry.first);
        }
        else
        {
            for (int32_t qid : QuestData::all_quests())
            {
                const auto& data = QuestData::get(qid);
                if (data.get_start_npc() > 0 && questlog.get_eligibility(static_cast<int16_t>(qid), true,
                    stats.get_stat(Maplestat::LEVEL), stats.get_job().get_id(), inventory, stats.get_mapid()) != Questlog::Eligibility::UNAVAILABLE)
                    ids.insert(static_cast<int16_t>(qid));
            }
        }
        entries.assign(ids.begin(), ids.end());
    }

    void UIQuestLog::build_rows()
    {
        rows.clear();
        std::map<std::string, std::vector<int16_t>> groups;
        for (int16_t qid : entries) groups[QuestText::category(qid)].push_back(qid);
        const int16_t text_width = row_rect(0).width() - px(2 * PAD) - px(ICON);
        for (auto& [category, quests] : groups)
        {
            std::sort(quests.begin(), quests.end(), [](int16_t a, int16_t b) {
                return QuestData::get(a).get_name() < QuestData::get(b).get_name();
            });
            const bool closed = collapsed.count(category) > 0;
            Text heading(Text::A12B, Text::LEFT, Text::WHITE,
                (closed ? "+ " : "- ") + category + " (" + std::to_string(quests.size()) + ")", 0, false);
            fit_text(heading, text_width);
            rows.push_back({-1, category, heading, ICON_AVAILABLE});
            if (closed) continue;
            for (int16_t qid : quests)
            {
                Icon icon = selected_tab() == TAB_AVAILABLE ? ICON_AVAILABLE :
                    selected_tab() == TAB_COMPLETED ? ICON_DONE : ICON_PROGRESS;
                if (selected_tab() == TAB_IN_PROGRESS &&
                    questlog.get_eligibility(qid, false, stats.get_stat(Maplestat::LEVEL), stats.get_job().get_id(),
                        inventory, stats.get_mapid()) == Questlog::Eligibility::AVAILABLE)
                    icon = ICON_READY;
                Text label(Text::A12M, Text::LEFT, qid == selected ? Text::WHITE : Text::LIGHTGREY,
                    QuestData::get(qid).get_name(), 0, false);
                fit_text(label, text_width);
                rows.push_back({qid, category, label, icon});
            }
        }
    }

    void UIQuestLog::build_detail()
    {
        if (selected < 0) return layout_detail();
        const auto& data = QuestData::get(selected);
        const bool available = selected_tab() == TAB_AVAILABLE;
        const bool in_progress = selected_tab() == TAB_IN_PROGRESS;
        int32_t npc_id = available ? data.get_start_npc() : data.get_end_npc();
        if (npc_id <= 0) npc_id = data.get_start_npc();
        const std::string npc = QuestText::npc_name(npc_id);

        title_string = data.get_name();
        subtitle_string = (data.get_min_level() ? "Level " + std::to_string(data.get_min_level()) + "+" : "All levels") +
            (npc.empty() ? "" : "  -  " + npc);

        const auto phase = available ? QuestData::NOT_STARTED : in_progress ? QuestData::IN_PROGRESS : QuestData::COMPLETED;
        std::string desc = data.get_desc(phase);
        if (desc.empty()) desc = data.get_desc(QuestData::NOT_STARTED);
        body_string = QuestText::plain(QuestText::format(desc, stats.get_name(), inventory, questlog));
        if (in_progress)
        {
            body_string += "\n\nObjectives\n";
            const auto& mobs = data.get_mob_requirements();
            for (size_t i = 0; i < mobs.size(); ++i)
                body_string += QuestText::mob_name(mobs[i].id) + ": " +
                    std::to_string(questlog.get_mob_progress(selected, i)) + "/" + std::to_string(mobs[i].count) + "\n";
            for (const auto& item : data.get_item_requirements())
            {
                const int32_t count = inventory.count_items(item.id);
                body_string += QuestText::item_name(item.id) + ": " + (item.count <= 0 ?
                    "must have none (" + std::to_string(count) + " held)" :
                    std::to_string(count) + "/" + std::to_string(item.count)) + "\n";
            }
            if (!npc.empty()) body_string += "\nReturn to " + npc + ".";
        }
        else if (available && !npc.empty())
            body_string += "\n\nTalk to " + npc + " to begin this quest.";

        if (selected_tab() != TAB_COMPLETED)
        {
            // Gender is not known here, so a reward is listed when either gender can receive it.
            const auto job = stats.get_job().get_id();
            std::string rewards;
            for (const auto& reward : data.get_item_rewards())
                if (reward.count > 0 && (QuestData::is_reward_eligible(reward, false, job) ||
                    QuestData::is_reward_eligible(reward, true, job)))
                    rewards += QuestText::item_name(reward.id) + " x" + std::to_string(reward.count) +
                        (reward.prop < 0 ? " (choose one)" : "") + "\n";
            if (!rewards.empty()) body_string += "\n\nRewards\n" + rewards;
        }
        layout_detail();
    }

    void UIQuestLog::layout_detail()
    {
        hint = Text(Text::A12M, Text::CENTER, Text::LIGHTGREY, "Select a quest to see its details.",
            std::max<int16_t>(px(MIN_TEXT), detail.width() - px(2 * PAD)), false);
        notice = Text(Text::A12M, Text::CENTER, Text::LIGHTGREY, empty_message(selected_tab()),
            std::max<int16_t>(px(MIN_TEXT), list.width() - px(2 * PAD)), false);
        if (selected < 0) return;
        const int16_t buttons_width = selected_tab() == TAB_IN_PROGRESS ? 2 * px(BUTTON_WIDTH) + px(GAP) : 0;
        const int16_t text_width = std::max<int16_t>(px(MIN_TEXT), head.width() - buttons_width);
        title = Text(Text::A12B, Text::LEFT, Text::WHITE, title_string, text_width, false);
        subtitle = Text(Text::A11M, Text::LEFT, Text::LIGHTGREY, subtitle_string, 0, false);
        fit_text(subtitle, text_width);
        body_text = Text(Text::A12M, Text::LEFT, Text::WHITE, body_string, std::max<int16_t>(px(MIN_TEXT), body.width()), false);
    }

    void UIQuestLog::update_extents()
    {
        list_scroll.set_extent(rows.size(), visible);
        step = static_cast<size_t>(std::max<int16_t>(1, px(SCROLL_STEP)));
        const size_t lines = (static_cast<size_t>(std::max<int16_t>(0, body_text.height())) + step - 1) / step;
        detail_scroll.set_extent(selected < 0 ? 0 : lines, static_cast<size_t>(std::max<int16_t>(1, body.height())) / step);
        sync_buttons();
    }

    void UIQuestLog::sync_buttons()
    {
        const bool shown = selected >= 0 && selected_tab() == TAB_IN_PROGRESS;
        buttons.at(BT_TRACK)->set_active(shown);
        buttons.at(BT_FORFEIT)->set_active(shown);
    }

    void UIQuestLog::layout_content()
    {
        const auto area = content();
        const int16_t gap = px(GAP), pad = px(PAD);
        const int16_t old_width = list.width();
        if (area.width() >= px(SIDE_BY_SIDE))
        {
            const auto list_width = std::clamp<int16_t>(area.width() * 2 / 5, px(LIST_MIN), px(LIST_MAX));
            list = rect(area.l(), area.l() + list_width, area.t(), area.b());
            detail = rect(list.r() + gap, area.r(), area.t(), area.b());
        }
        else
        {
            const auto list_height = std::max<int16_t>(px(2 * ROW), area.height() * 2 / 5);
            list = rect(area.l(), area.r(), area.t(), area.t() + list_height);
            detail = rect(area.l(), area.r(), list.b() + gap, area.b());
        }

        const int16_t bar = Constants::touch_first() ? px(TOUCH_BAR) : px(BAR);
        row_height = px(ROW);
        visible = std::max<size_t>(1, static_cast<size_t>(std::max(0, list.height() - 2 * pad) / row_height));
        list_scroll.set_area(rect(list.r() - pad / 2 - bar, list.r() - pad / 2, list.t() + pad, list.b() - pad));
        detail_scroll.set_area(rect(detail.r() - pad / 2 - bar, detail.r() - pad / 2, detail.t() + pad, detail.b() - pad));

        const int16_t button_width = px(BUTTON_WIDTH), button_height = px(44) + PanelButton::LABEL_HEIGHT;
        head = rect(detail.l() + pad, detail.r() - pad, detail.t() + pad, detail.t() + pad + button_height);
        body = rect(head.l(), detail.r() - pad - bar - pad / 2, head.b() + pad / 2, detail.b() - pad);
        const auto place = [this](uint16_t id, const Rectangle<int16_t>& screen) {
            static_cast<PanelButton&>(*buttons.at(id)).set_area({screen.getlt() - position, screen.getrb() - position});
        };
        place(BT_FORFEIT, rect(head.r() - button_width, head.r(), head.t(), head.b()));
        place(BT_TRACK, rect(head.r() - 2 * button_width - gap, head.r() - button_width - gap, head.t(), head.b()));

        if (list.width() != old_width) stale = true;
        layout_detail();
        update_extents();
    }

    Rectangle<int16_t> UIQuestLog::row_rect(size_t slot) const
    {
        const int16_t pad = px(PAD);
        const int16_t top = list.t() + pad + static_cast<int16_t>(slot) * row_height;
        const int16_t right = list.r() - pad - (Constants::touch_first() ? px(TOUCH_BAR) : px(BAR)) - pad / 2;
        return rect(list.l() + pad, right, top, top + row_height);
    }

    void UIQuestLog::draw_row(const Row& row, const Rectangle<int16_t>& box) const
    {
        const bool heading = row.qid < 0;
        const bool chosen = row.qid == selected;
        if (heading || chosen)
            UIStyle::draw_panel(box, UIStyle::CELL_RADIUS, heading ? UIStyle::PANEL : UIStyle::BUTTON_HOVER,
                chosen ? UIStyle::ACCENT : UIStyle::PANEL_BORDER);
        int16_t x = box.l() + px(PAD);
        if (!heading && icons[row.icon].is_valid())
        {
            const auto& icon = icons[row.icon];
            icon.draw(Point<int16_t>(x, box.get_vertical().center() - icon.get_dimensions().y() / 2) + icon.get_origin());
            x += px(ICON);
        }
        row.label.draw({x, static_cast<int16_t>(box.get_vertical().center() - row.label.height() / 2)});
    }

    void UIQuestLog::draw_content(float) const
    {
        UIStyle::draw_panel(list, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::BAR_BORDER);
        UIStyle::draw_panel(detail, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::BAR_BORDER);

        for (size_t slot = 0; slot < visible && first_row() + slot < rows.size(); ++slot)
            draw_row(rows[first_row() + slot], row_rect(slot));
        list_scroll.draw();
        if (!stale && rows.empty())
            notice.draw({static_cast<int16_t>(list.get_horizontal().center()),
                static_cast<int16_t>(list.get_vertical().center() - notice.height() / 2)});

        if (selected < 0)
        {
            hint.draw({static_cast<int16_t>(detail.get_horizontal().center()),
                static_cast<int16_t>(detail.get_vertical().center() - hint.height() / 2)});
            return;
        }
        const int16_t subtitle_top = head.b() - subtitle.height();
        title.draw_clipped(head.getlt(), {head.t(), subtitle_top});
        subtitle.draw({head.l(), subtitle_top});
        body_text.draw_clipped({body.l(), static_cast<int16_t>(body.t() - static_cast<int16_t>(detail_scroll.first() * step))},
            {body.t(), body.b()});
        detail_scroll.draw();
    }

    int UIQuestLog::row_at(Point<int16_t> cursorpos) const
    {
        for (size_t slot = 0; slot < visible && first_row() + slot < rows.size(); ++slot)
            if (row_rect(slot).contains(cursorpos))
                return static_cast<int>(first_row() + slot);
        return -1;
    }

    void UIQuestLog::select_row(size_t index)
    {
        const auto chosen = rows.at(index);
        if (chosen.qid < 0)
        {
            if (!collapsed.erase(chosen.category)) collapsed.insert(chosen.category);
        }
        else if (chosen.qid != selected)
        {
            selected = chosen.qid;
            detail_scroll.reset();
        }
        build_rows();
        build_detail();
        update_extents();
    }

    void UIQuestLog::send_scroll(double yoffset)
    {
        (over_detail && selected >= 0 ? detail_scroll : list_scroll).scroll_wheel(yoffset);
    }

    UIElement::CursorResult UIQuestLog::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        over_detail = detail.contains(cursorpos);
        if (list_scroll.cursor(cursorpos, down) || (selected >= 0 && detail_scroll.cursor(cursorpos, down)))
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (const int row = row_at(cursorpos); row >= 0)
        {
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && row_press != press)
            {
                row_press = press;
                select_row(static_cast<size_t>(row));
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIQuestLog::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (list_scroll.cursor(cursorpos, down) || detail_scroll.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIQuestLog::button_pressed(uint16_t id)
    {
        if (!active || selected < 0) return Button::NORMAL;
        if (id == BT_TRACK)
        {
            if (auto tracker = UI::get().get_element<UIQuestTracker>())
                tracker->toggle_quest(selected);
        }
        else if (id == BT_FORFEIT && questlog.is_active(selected))
        {
            const int16_t qid = selected;
            UI::get().emplace<UIYesNo>("Forfeit this quest? Your progress will be lost.", [qid](bool yes) {
                if (yes)
                    ForfeitQuestPacket(qid).dispatch();
            });
        }
        return Button::NORMAL;
    }
}
