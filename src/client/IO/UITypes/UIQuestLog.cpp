#include "UIQuestLog.h"

#include "UIQuestTracker.h"
#include "UINotice.h"
#include "../UI.h"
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
#include <set>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double PAD = 12;
        constexpr double GAP = 8;
        constexpr double TARGET = 44;
        constexpr double TITLE = 20;
        constexpr double SUBTITLE = 16;
        constexpr double BAR = 10;
        constexpr double MIN_TEXT = 40;
        constexpr double SCROLL_STEP = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        const char* empty_message(size_t tab)
        {
            switch (tab)
            {
            case 0: return "No quests in progress.";
            case 1: return "No quests are available.";
            default: return "No completed quests.";
            }
        }
    }

    UIQuestLog::UIQuestLog(const CharStats& in_stats, const Inventory& in_inventory, const Questlog& in_questlog)
        : UIPanel("Quests", {"In Progress", "Available", "Completed"}, NAVIGATION),
          stats(in_stats), inventory(in_inventory), questlog(in_questlog)
    {
        buttons[BT_TRACK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Track", PanelButton::SECONDARY);
        buttons[BT_FORFEIT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Forfeit", PanelButton::TERTIARY);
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
        cards.reset();
        detail_scroll.reset();
        stale = true;
    }

    void UIQuestLog::rebuild()
    {
        stale = false;
        rebuild_entries();
        if (std::find(entries.begin(), entries.end(), pending) != entries.end())
        {
            selected = pending;
            detail_scroll.reset();
        }
        pending = -1;
        if (std::find(entries.begin(), entries.end(), selected) == entries.end())
            selected = -1;
        build_cards();
        build_detail();
        update_extents();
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
        // Grouped by region, then by name.
        entries.assign(ids.begin(), ids.end());
        std::stable_sort(entries.begin(), entries.end(), [](int16_t a, int16_t b) {
            const auto region_a = QuestText::category(a), region_b = QuestText::category(b);
            return region_a != region_b ? region_a < region_b : QuestData::get(a).get_name() < QuestData::get(b).get_name();
        });
    }

    std::string UIQuestLog::progress(int16_t qid) const
    {
        const auto& data = QuestData::get(qid);
        if (selected_tab() == TAB_AVAILABLE)
            return data.get_min_level() ? "Lv. " + std::to_string(data.get_min_level()) : "";
        if (selected_tab() == TAB_COMPLETED) return "";
        if (questlog.get_eligibility(qid, false, stats.get_stat(Maplestat::LEVEL), stats.get_job().get_id(), inventory,
            stats.get_mapid()) == Questlog::Eligibility::AVAILABLE)
            return "Ready";
        int32_t done = 0, needed = 0;
        const auto& mobs = data.get_mob_requirements();
        for (size_t i = 0; i < mobs.size(); ++i)
        {
            needed += mobs[i].count;
            done += std::min<int32_t>(questlog.get_mob_progress(qid, i), mobs[i].count);
        }
        for (const auto& item : data.get_item_requirements())
            if (item.count > 0)
            {
                needed += item.count;
                done += std::min<int32_t>(inventory.count_items(item.id), item.count);
            }
        return needed > 0 ? std::to_string(done) + "/" + std::to_string(needed) : "";
    }

    void UIQuestLog::build_cards()
    {
        std::vector<PanelList::Row> rows;
        for (int16_t qid : entries)
        {
            const std::string meta = progress(qid);
            const Icon icon = selected_tab() == TAB_AVAILABLE ? ICON_AVAILABLE : selected_tab() == TAB_COMPLETED ?
                ICON_DONE : meta == "Ready" ? ICON_READY : ICON_PROGRESS;
            PanelList::Row row{icons[icon], QuestData::get(qid).get_name(), meta};
            row.note = QuestText::category(qid);
            rows.push_back(std::move(row));
        }
        cards.set_rows(rows);
        const auto at = std::find(entries.begin(), entries.end(), selected);
        cards.select(at == entries.end() ? -1 : static_cast<int>(at - entries.begin()));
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
        hint = Text(Text::A12M, Text::CENTER, Text::WHITE, "Select a quest to see its details.",
            std::max<int16_t>(px(MIN_TEXT), detail.width() - px(2 * PAD)), false);
        notice = Text(Text::A12M, Text::CENTER, Text::WHITE, empty_message(selected_tab()),
            std::max<int16_t>(px(MIN_TEXT), list.width() - px(2 * PAD)), false);
        if (selected < 0) return;
        title = Text(Text::A13B, Text::LEFT, Text::WHITE, title_string);
        fit_text(title, head.width());
        subtitle = Text(Text::A11M, Text::LEFT, Text::WHITE, subtitle_string);
        fit_text(subtitle, head.width());
        body_text = Text(Text::A12M, Text::LEFT, Text::SLATE, body_string, std::max<int16_t>(px(MIN_TEXT), body.width()),
            false);
    }

    void UIQuestLog::update_extents()
    {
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
        const auto columns = panes({55, 45});
        const int pad = px(PAD), gap = px(GAP), target = px(TARGET);
        list = make_rect(columns[0].l() + pad, columns[0].r() - pad, columns[0].t() + pad, columns[0].b() - pad);
        detail = columns[1];
        cards.set_area(list);

        // Detail: title and subtitle, the scrolling body, and Forfeit and Track at the bottom.
        const auto inner = make_rect(detail.l() + pad, detail.r() - pad, detail.t() + pad, detail.b() - pad);
        head = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + px(TITLE) + px(SUBTITLE));
        const int footer = inner.b() - target;
        body = make_rect(inner.l(), inner.r() - px(BAR) - gap, head.b() + gap, footer - gap);
        detail_scroll.set_area(make_rect(inner.r() - px(BAR), inner.r(), body.t(), body.b()));
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(BT_TRACK).get()),
            static_cast<PanelButton*>(buttons.at(BT_FORFEIT).get())},
            Rect(Point<int16_t>(inner.l(), footer) - position, inner.getrb() - position));

        layout_detail();
        update_extents();
    }

    void UIQuestLog::draw_content(float) const
    {
        UIStyle::draw_rounded(detail, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(detail.l(), detail.l() + 1, detail.t(), detail.b()), 0, UIStyle::DIVIDER);
        cards.draw();
        if (!stale && entries.empty())
            draw_text_in(notice, list, Text::CENTER, UIStyle::TEXT_MUTED);

        if (selected < 0)
        {
            hint.draw(DrawArgument(Point<int16_t>(detail.get_horizontal().center(),
                static_cast<int16_t>(detail.get_vertical().center() - hint.height() / 2)), UIStyle::TEXT_MUTED));
            return;
        }
        draw_text_in(title, make_rect(head.l(), head.r(), head.t(), head.t() + px(TITLE)), Text::LEFT, UIStyle::TEXT);
        draw_text_in(subtitle, make_rect(head.l(), head.r(), head.b() - px(SUBTITLE), head.b()), Text::LEFT,
            UIStyle::TEXT_MUTED);
        UIStyle::draw_rounded(make_rect(head.l(), detail.r() - px(PAD), head.b() + px(GAP) / 2 - 1,
            head.b() + px(GAP) / 2), 0, UIStyle::DIVIDER);
        body_text.draw_clipped({body.l(), static_cast<int16_t>(body.t() - static_cast<int16_t>(detail_scroll.first() * step))},
            {body.t(), body.b()});
        detail_scroll.draw();
    }

    void UIQuestLog::select(int16_t qid)
    {
        if (qid == selected) return;
        selected = qid;
        detail_scroll.reset();
        build_cards();
        build_detail();
        update_extents();
    }

    void UIQuestLog::send_scroll(double yoffset)
    {
        if (over_detail && selected >= 0) detail_scroll.scroll_wheel(yoffset);
        else cards.scroll_wheel(yoffset);
    }

    UIElement::CursorResult UIQuestLog::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        over_detail = detail.contains(cursorpos);
        if (cards.cursor(cursorpos, down) || (selected >= 0 && detail_scroll.cursor(cursorpos, down)))
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (const int row = cards.row_at(cursorpos); row >= 0)
        {
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && row_press != press)
            {
                row_press = press;
                select(entries[static_cast<size_t>(row)]);
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIQuestLog::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (cards.cursor(cursorpos, down) || detail_scroll.cursor(cursorpos, down))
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
