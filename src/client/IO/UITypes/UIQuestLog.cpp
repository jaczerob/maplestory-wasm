#include "UIQuestLog.h"

#include "UIQuestTracker.h"
#include "UINotice.h"
#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/QuestText.h"
#include "../Components/TextFit.h"
#include "../../Character/CharStats.h"
#include "../../Character/Inventory/Inventory.h"
#include "../../Character/Look/CharLook.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Data/QuestData.h"
#include "../../Net/Packets/QuestPackets.h"
#include "../../Util/Misc.h"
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
        constexpr double INSET = 8;
        constexpr double GAP = 8;
        constexpr double TILE_GAP = 6;
        constexpr double TARGET = 44;
        constexpr double LINE = 16;
        constexpr double BAND = 26;
        constexpr double TILE = 48;
        constexpr double STRIP = 14;
        constexpr double BAR = 10;
        constexpr double MIN_TEXT = 40;
        constexpr double SCROLL_STEP = 16;
        // Shares of the body: the detail pane's width and a quest card's height; the preview's share of the pane.
        constexpr int DETAIL_PERCENT = 35;
        constexpr int CARD_PERCENT = 13;
        constexpr int PREVIEW_PERCENT = 26;
        // Reward tiles fit at least this many to a row.
        constexpr int TILES = 4;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        Rect inset(const Rect& rect, int by)
        {
            return make_rect(rect.l() + by, rect.r() - by, rect.t() + by, rect.b() - by);
        }

        // Single-line text centred in rect, shrunk when wider than it.
        void draw_fitted(const Text& text, const Rect& rect, const Color& tint)
        {
            const float scale = text_fit_scale(text, rect);
            if (scale > 0 && scale < 1) draw_text_scaled_in(text, rect, tint, scale);
            else draw_text_in(text, rect, Text::CENTER, tint);
        }

        // Icon centred in area, shrunk to fit it.
        void draw_icon_in(const Texture& icon, const Rect& area)
        {
            const auto size = icon.get_dimensions();
            const int largest = std::max<int>(size.x(), size.y());
            if (largest <= 0) return;
            const double scale = std::min(1.0, std::min(area.width(), area.height()) / static_cast<double>(largest));
            const Point<int16_t> stretch(static_cast<int16_t>(size.x() * scale), static_cast<int16_t>(size.y() * scale));
            const Point<int16_t> corner(static_cast<int16_t>(area.get_horizontal().center() - stretch.x() / 2),
                static_cast<int16_t>(area.get_vertical().center() - stretch.y() / 2));
            icon.draw(DrawArgument(corner + icon.get_origin(), stretch));
        }

        std::string number(int64_t value)
        {
            std::string text = std::to_string(value);
            string_format::split_number(text);
            return text;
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

    UIQuestLog::UIQuestLog(const CharStats& in_stats, const Inventory& in_inventory, const Questlog& in_questlog,
        const CharLook* in_look)
        : UIPanel("Quests", {"In Progress", "Available", "Completed"}, NAVIGATION),
          stats(in_stats), inventory(in_inventory), questlog(in_questlog), look(in_look),
          level_label(Text::A12M, Text::LEFT, Text::WHITE, "Starting Lv."),
          rewards_label(Text::A12M, Text::LEFT, Text::WHITE, "Rewards"),
          no_rewards(Text::A12M, Text::LEFT, Text::WHITE, "No rewards listed"),
          exp_mark(Text::A13B, Text::LEFT, Text::WHITE, "EXP")
    {
        buttons[BT_TRACK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Track", PanelButton::PRIMARY);
        buttons[BT_FORFEIT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Forfeit", PanelButton::SECONDARY);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIQuestLog::load_art()
    {
        const auto raw = nl::nx::item["Special"]["0900.img"]["09000003"]["iconRaw"];
        meso_icon = Texture(raw["0"] ? raw["0"] : raw);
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
        progress_text.clear();
        int16_t widest = 0;
        for (int16_t qid : entries)
        {
            PanelList::Row row{{}, QuestData::get(qid).get_name()};
            row.tag = "[" + QuestText::category(qid) + "]";
            rows.push_back(std::move(row));
            progress_text.emplace_back(Text::A12B, Text::LEFT, Text::WHITE, progress(qid));
            widest = std::max(widest, progress_text.back().width());
        }
        cards.set_rows(rows);
        cards.set_action_width(widest);
        const auto at = std::find(entries.begin(), entries.end(), selected);
        cards.select(at == entries.end() ? -1 : static_cast<int>(at - entries.begin()));
    }

    void UIQuestLog::build_detail()
    {
        rewards.clear();
        if (selected < 0) return layout_detail();
        const auto& data = QuestData::get(selected);
        const bool available = selected_tab() == TAB_AVAILABLE;
        const bool in_progress = selected_tab() == TAB_IN_PROGRESS;
        int32_t npc_id = available ? data.get_start_npc() : data.get_end_npc();
        if (npc_id <= 0) npc_id = data.get_start_npc();
        const std::string npc = QuestText::npc_name(npc_id);

        title_string = data.get_name();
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

        build_rewards(selected);
        layout_detail();
    }

    void UIQuestLog::build_rewards(int16_t qid)
    {
        const auto& data = QuestData::get(qid);
        const auto tile = [this](Texture icon, const std::string& count, bool exp = false) {
            rewards.push_back({std::move(icon), Text(Text::A11B, Text::LEFT, Text::WHITE, count), exp});
        };
        if (data.get_exp_reward() > 0) tile({}, number(data.get_exp_reward()), true);
        if (data.get_meso_reward() > 0) tile(meso_icon, "x" + number(data.get_meso_reward()));
        // Gender is not known here, so an item is listed when either gender can receive it.
        const auto job = stats.get_job().get_id();
        for (const auto& reward : data.get_item_rewards())
            if (reward.count > 0 && (QuestData::is_reward_eligible(reward, false, job) ||
                QuestData::is_reward_eligible(reward, true, job)))
                tile(ItemData::get(reward.id).get_icon(false), "x" + number(reward.count));
    }

    bool UIQuestLog::actionable() const
    {
        return selected >= 0 && selected_tab() == TAB_IN_PROGRESS;
    }

    void UIQuestLog::layout_detail()
    {
        const int gap = px(GAP);
        hint = Text(Text::A12M, Text::CENTER, Text::WHITE, "Select a quest to see its details.",
            std::max<int16_t>(px(MIN_TEXT), detail.width() - 2 * px(INSET)), false);
        notice = Text(Text::A12M, Text::CENTER, Text::WHITE, empty_message(selected_tab()),
            std::max<int16_t>(px(MIN_TEXT), list.width() - px(2 * PAD)), false);
        name = Text(Text::A12M, Text::LEFT, Text::WHITE, stats.get_name());
        fit_text(name, preview.width());
        // The description fills the pane between the reward row and the buttons, or the bottom without them.
        body = make_rect(tiles.l(), tiles.r() - px(BAR) - gap, tiles.b() + gap, actionable() ? footer.t() - gap : footer.b());
        detail_scroll.set_area(make_rect(tiles.r() - px(BAR), tiles.r(), body.t(), body.b()));
        if (selected < 0) return;
        title = Text(Text::A13B, Text::LEFT, Text::WHITE, title_string);
        fit_text(title, band.width() - 2 * gap);
        const auto& data = QuestData::get(selected);
        level_value = Text(Text::A12B, Text::LEFT, Text::WHITE, "Lv. " + std::to_string(std::max<int>(1, data.get_min_level())));
        const size_t shown = shown_rewards();
        more = Text(Text::A13B, Text::LEFT, Text::WHITE, rewards.size() > shown ?
            "+" + std::to_string(rewards.size() - shown + 1) : "");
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
        buttons.at(BT_TRACK)->set_active(actionable());
        buttons.at(BT_FORFEIT)->set_active(actionable());
    }

    size_t UIQuestLog::shown_rewards() const
    {
        const int tile = tiles.height(), tile_gap = px(TILE_GAP);
        const auto fit = static_cast<size_t>(tile > 0 ? (tiles.width() + tile_gap) / (tile + tile_gap) : 0);
        return std::min(rewards.size(), fit);
    }

    Rectangle<int16_t> UIQuestLog::reward_bounds(size_t index) const
    {
        if (index >= shown_rewards()) return {};
        const int left = tiles.l() + static_cast<int>(index) * (tiles.height() + px(TILE_GAP));
        return make_rect(left, left + tiles.height(), tiles.t(), tiles.b());
    }

    void UIQuestLog::layout_content()
    {
        const auto columns = panes({100 - DETAIL_PERCENT, DETAIL_PERCENT});
        const int gap = px(GAP), line = px(LINE), target = px(TARGET);
        list = inset(columns[0], px(PAD));
        detail = columns[1];
        const int card = std::max<int>(UIPanel::body().height() * CARD_PERCENT / 100, Constants::touch_first() ? target : 0);
        cards.set_area(list, static_cast<int16_t>(card), false);

        // Detail, top down: the character, the title band, the starting level, the reward row under its label, the
        // description, and Forfeit and Track at the bottom.
        const auto inner = inset(detail, px(INSET));
        preview = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + inner.height() * PREVIEW_PERCENT / 100);
        band = make_rect(inner.l(), inner.r(), preview.b() + gap, preview.b() + gap + px(BAND));
        level_row = make_rect(inner.l(), inner.r(), band.b() + gap / 2, band.b() + gap / 2 + line);
        const int tile = std::min<int>(px(TILE), (inner.width() - (TILES - 1) * px(TILE_GAP)) / TILES);
        tiles = make_rect(inner.l(), inner.r(), level_row.b() + line, level_row.b() + line + tile);
        footer = make_rect(inner.l(), inner.r(), inner.b() - target, inner.b());
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(BT_TRACK).get()),
            static_cast<PanelButton*>(buttons.at(BT_FORFEIT).get())},
            Rect(footer.getlt() - position, footer.getrb() - position), true);

        layout_detail();
        update_extents();
    }

    void UIQuestLog::draw_content(float) const
    {
        UIStyle::draw_rounded(detail, 0, UIStyle::CARD);
        UIStyle::draw_rounded(make_rect(detail.l(), detail.l() + 1, detail.t(), detail.b()), 0, UIStyle::DIVIDER);
        cards.draw();
        for (size_t i = cards.first(); i < entries.size() && i < cards.first() + cards.visible(); ++i)
            if (const auto area = cards.action_bounds(i); !area.empty())
                draw_text_in(progress_text[i], area, Text::RIGHT,
                    static_cast<int>(i) == cards.selected() ? UIStyle::TEXT : UIStyle::ORANGE);
        if (!stale && entries.empty())
            draw_text_in(notice, list, Text::CENTER, UIStyle::TEXT_MUTED);

        // The character over its name on a soft backdrop.
        const int line = px(LINE);
        draw_backdrop(preview);
        const auto name_row = make_rect(preview.l(), preview.r(), preview.b() - line - px(INSET) / 2,
            preview.b() - px(INSET) / 2);
        if (look)
            look->draw({preview.get_horizontal().center(), name_row.t()}, false, Stance::STAND1, Expression::DEFAULT);
        draw_text_in(name, name_row, Text::CENTER, UIStyle::TEXT_MUTED);

        if (selected < 0)
        {
            const auto rest = make_rect(detail.l(), detail.r(), preview.b(), detail.b());
            hint.draw(DrawArgument(Point<int16_t>(rest.get_horizontal().center(),
                static_cast<int16_t>(rest.get_vertical().center() - hint.height() / 2)), UIStyle::TEXT_MUTED));
            return;
        }
        UIStyle::draw_rounded(band, UIStyle::SLOT_RADIUS, UIStyle::WELL);
        draw_text_in(title, band, Text::CENTER, UIStyle::TEXT);
        draw_text_in(level_label, level_row, Text::LEFT, UIStyle::TEXT);
        draw_text_in(level_value, level_row, Text::RIGHT, UIStyle::ORANGE);
        draw_text_in(rewards_label, make_rect(tiles.l(), tiles.r(), level_row.b(), tiles.t()), Text::LEFT, UIStyle::TEXT);
        if (rewards.empty())
            draw_text_in(no_rewards, tiles, Text::LEFT, UIStyle::TEXT_MUTED);

        // Reward tiles: the icon (or EXP lettering) over a dark count strip; the last tile counts any left over.
        const size_t shown = shown_rewards();
        for (size_t i = 0; i < shown; ++i)
        {
            const auto tile = reward_bounds(i);
            UIStyle::draw_rounded(tile, UIStyle::SLOT_RADIUS, UIStyle::SLOT);
            if (i + 1 == shown && !more.empty())
            {
                draw_text_in(more, tile, Text::CENTER, UIStyle::TEXT);
                continue;
            }
            // The strip overlays the lower part of the icon, as in MSM.
            const int strip_height = px(STRIP);
            const auto strip = make_rect(tile.l(), tile.r(), tile.b() - strip_height, tile.b());
            const auto& reward = rewards[i];
            if (reward.exp)
                draw_fitted(exp_mark, make_rect(tile.l(), tile.r(), tile.t(), strip.t()), UIStyle::ORANGE);
            else
                draw_icon_in(reward.icon, make_rect(tile.l(), tile.r(), tile.t(), tile.b() - strip_height / 2));
            UIStyle::draw_rounded(strip, 0, UIStyle::TRACK);
            draw_fitted(reward.count, inset(strip, 1), Color::WHITE);
        }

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
