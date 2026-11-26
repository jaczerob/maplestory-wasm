#include "UIQuestTracker.h"

#include "UIQuestLog.h"
#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/QuestText.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"
#include "../../Constants.h"
#include "../../Character/Inventory/Inventory.h"
#include "../../Data/QuestData.h"
#include "../../Gameplay/Stage.h"
#include "../../Graphics/Geometry.h"
#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

#include <algorithm>

namespace jrc
{
    UIQuestTracker::UIQuestTracker(const Inventory& in_inventory, const Questlog& in_questlog)
        : UIDragElement({}), inventory(in_inventory), questlog(in_questlog)
    {
        header = {Text::A11B, Text::LEFT, Text::WHITE};
        empty = {Text::A11M, Text::LEFT, Text::WHITE, "No quests being tracked.", 200, false};
        more = {Text::A11M, Text::LEFT, Text::YELLOW, "Click title for all objectives.", 200, false};
        glyph_collapse = {Text::A13B, Text::LEFT, Text::WHITE, "-"};
        glyph_expand = {Text::A13B, Text::LEFT, Text::WHITE, "+"};
        for (size_t i = 0; i < MAX_TRACKED; ++i)
            buttons[BT_QUEST0 + i] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>(1, 18));
        buttons[BT_TOGGLE] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>(1, HEADER));
        active = true;
        reanchor();
        refresh();
    }

    void UIQuestTracker::draw(float inter) const
    {
        if (area.empty()) return;
        if (collapsed)
        {
            draw_collapsed();
            return;
        }
        UIStyle::draw_panel(get_bounds(), UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        header.draw(position + Point<int16_t>(PAD, (HEADER - header.height()) / 2));
        const auto toggle = buttons.at(BT_TOGGLE)->bounds(position);
        UIStyle::draw_panel({toggle.l(), toggle.r(), static_cast<int16_t>(toggle.t() + CELL_INSET),
            static_cast<int16_t>(toggle.b() - CELL_INSET)}, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::ACCENT);
        glyph_collapse.draw({static_cast<int16_t>(toggle.get_horizontal().center() - glyph_collapse.width() / 2),
            static_cast<int16_t>(toggle.t() + (HEADER - glyph_collapse.height()) / 2)});
        if (tracked.empty()) empty.draw(position + Point<int16_t>(10, 28));
        int16_t y = 27;
        for (const auto& quest : tracked)
        {
            quest.title.draw(position + Point<int16_t>(10, y));
            quest.objectives.draw_clipped(position + Point<int16_t>(16, y + quest.title.height() + 2),
                {static_cast<int16_t>(position.y() + y + quest.title.height()),
                 static_cast<int16_t>(position.y() + y + quest.title.height() + 82)});
            if (quest.objectives.height() > 80)
                more.draw(position + Point<int16_t>(16, y + quest.title.height() + 82));
            y += quest.height;
        }
        draw_buttons(inter);
    }

    Rectangle<int16_t> UIQuestTracker::journal_button() const
    {
        const int16_t target = Constants::ui_pixels(44);
        if (popover.width() < target || popover.height() < target) return {};
        return {popover.l(), popover.r(), popover.t(), static_cast<int16_t>(popover.t() + target)};
    }

    void UIQuestTracker::draw_collapsed() const
    {
        UIStyle::draw_panel(area, UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        const int16_t label_height = summary_progress.empty() ? area.height() : area.height() / 2;
        const auto split = static_cast<int16_t>(area.t() + label_height);
        const auto x = static_cast<int16_t>(area.l() + PAD);
        summary_title.draw_clipped({x, static_cast<int16_t>(area.t() +
            std::max<int16_t>(0, label_height - summary_title.height()) / 2)}, {area.t(), split});
        if (!summary_progress.empty())
            summary_progress.draw_clipped({x, split}, {split, area.b()});
        glyph_expand.draw({static_cast<int16_t>(area.r() - PAD - glyph_expand.width()),
            static_cast<int16_t>(area.get_vertical().center() - glyph_expand.height() / 2)});

        const auto journal = journal_button();
        if (!expanded || journal.empty()) return;
        UIStyle::draw_panel(popover, UIStyle::PANEL_RADIUS, UIStyle::PANEL, UIStyle::PANEL_BORDER);
        UIStyle::draw_panel(journal, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::ACCENT);
        detail_title.draw_clipped({static_cast<int16_t>(popover.l() + PAD),
            static_cast<int16_t>(journal.get_vertical().center() - detail_title.height() / 2)},
            {journal.t(), journal.b()});
        if (journal.b() >= popover.b()) return;
        details.draw_clipped({static_cast<int16_t>(popover.l() + PAD), journal.b()}, {journal.b(), popover.b()});
    }

    void UIQuestTracker::update()
    {
        const auto previous = area;
        const bool was_collapsed = collapsed;
        reanchor();
        if (previous != area || was_collapsed != collapsed) refresh();
        UIElement::update();
    }

    void UIQuestTracker::update_screen(int16_t, int16_t)
    {
        reanchor();
        refresh();
    }

    bool UIQuestTracker::is_in_range(Point<int16_t> cursorpos) const
    {
        if (area.empty()) return false;
        if (collapsed)
            return area.contains(cursorpos) || (expanded && !journal_button().empty() && popover.contains(cursorpos));
        // The whole panel claims input so taps never reach the world behind it.
        return get_bounds().contains(cursorpos);
    }

    Rectangle<int16_t> UIQuestTracker::get_bounds() const
    {
        if (!collapsed) return UIWindow::get_bounds();
        if (!expanded || journal_button().empty()) return area;
        return {area.l(), std::max(area.r(), popover.r()), area.t(), std::max(area.b(), popover.b())};
    }

    void UIQuestTracker::press_launcher()
    {
        if (forced)
        {
            expanded = !expanded;
            return;
        }
        user_collapsed = false;
        reanchor();
        refresh();
    }

    UIElement::CursorResult UIQuestTracker::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!collapsed)
        {
            const auto result = UIWindow::send_window_cursor(down, cursorpos);
            if (result.handled || !is_in_range(cursorpos)) return result;
            return {Cursor::IDLE, true};
        }
        const bool claimed = is_in_range(cursorpos);
        const bool summary = area.contains(cursorpos);
        const auto journal = journal_button();
        const bool open_details = expanded && journal.contains(cursorpos);
        const auto press = UI::get().get_cursor_press_id();
        if (down && (summary || open_details) && press != last_press)
        {
            last_press = press;
            if (open_details || (journal.empty() && forced)) open_journal(tracked.empty() ? -1 : tracked.front().qid);
            else press_launcher();
        }
        return {summary || open_details ? Cursor::CANCLICK : Cursor::IDLE, claimed};
    }

    UIElement::Type UIQuestTracker::get_type() const { return TYPE; }

    void UIQuestTracker::reanchor()
    {
        const auto layout = UnifiedHudLayout::current();
        forced = layout.quest_collapsed;
        collapsed = forced || user_collapsed;
        area = layout.quest;
        popover = forced ? layout.quest_panel : Rectangle<int16_t>();
        if (collapsed && !forced && !area.empty())
            area = {area.l(), area.r(), area.t(),
                static_cast<int16_t>(area.t() + std::min<int16_t>(area.height(), Constants::ui_pixels(44)))};
        if (!forced) expanded = false;
        dragarea = {};
        position = area.getlt();
    }

    void UIQuestTracker::toggle_quest(int16_t qid)
    {
        if (!questlog.is_active(qid)) return;
        bool visible = std::any_of(tracked.begin(), tracked.end(), [qid](const auto& quest) { return quest.qid == qid; });
        preferred.erase(std::remove(preferred.begin(), preferred.end(), qid), preferred.end());
        if (visible) excluded.insert(qid);
        else
        {
            excluded.erase(qid);
            preferred.insert(preferred.begin(), qid);
        }
        refresh();
    }

    void UIQuestTracker::open_journal(int16_t qid)
    {
        if (!UI::get().get_element<UIQuestLog>())
        {
            auto& player = Stage::get().get_player();
            UI::get().emplace<UIQuestLog>(player.get_stats(), player.get_inventory(), player.get_quests());
        }
        if (auto journal = UI::get().get_element<UIQuestLog>())
        {
            if (!journal->is_active()) journal->toggle_active();
            if (qid >= 0) journal->show_quest(qid);
        }
    }

    Button::State UIQuestTracker::button_pressed(uint16_t id)
    {
        if (id == BT_TOGGLE)
        {
            user_collapsed = true;
            reanchor();
            refresh();
        }
        else if (id < BT_QUEST0 + tracked.size())
            open_journal(tracked[id - BT_QUEST0].qid);
        return Button::NORMAL;
    }

    void UIQuestTracker::refresh()
    {
        tracked.clear();
        // Completed/forfeited quests must not remain hidden when accepted again.
        for (auto it = excluded.begin(); it != excluded.end();)
            if (!questlog.is_active(*it)) it = excluded.erase(it); else ++it;
        preferred.erase(std::remove_if(preferred.begin(), preferred.end(), [this](int16_t qid) {
            return !questlog.is_active(qid);
        }), preferred.end());
        std::vector<int16_t> ids = preferred;
        auto add = [&](int16_t qid) {
            if (!excluded.count(qid) && std::find(ids.begin(), ids.end(), qid) == ids.end()) ids.push_back(qid);
        };
        for (const auto& entry : questlog.get_started()) add(entry.first);
        for (const auto& entry : questlog.get_in_progress()) add(entry.first);
        const auto width = std::max<int16_t>(MIN_TEXT_WIDTH + 30, area.width());
        body_height = 3;
        for (int16_t qid : ids)
        {
            if (tracked.size() == MAX_TRACKED) break;
            const auto& data = QuestData::get(qid);
            TrackedQuest quest;
            quest.qid = qid;
            quest.title = {Text::A11B, Text::LEFT, Text::YELLOW, data.get_name(), static_cast<int16_t>(width - 20), false};
            std::string body;
            const auto& mobs = data.get_mob_requirements();
            for (size_t i = 0; i < mobs.size(); ++i)
                body += QuestText::mob_name(mobs[i].id) + ": " + std::to_string(questlog.get_mob_progress(qid, i)) +
                    "/" + std::to_string(mobs[i].count) + "\\n";
            for (const auto& item : data.get_item_requirements())
            {
                int32_t count = inventory.count_items(item.id);
                body += QuestText::item_name(item.id) + ": " +
                    (item.count <= 0 ? "must have none (" + std::to_string(count) + " held)" :
                        std::to_string(count) + "/" + std::to_string(item.count)) + "\\n";
            }
            if (body.empty())
            {
                std::string name = QuestText::npc_name(data.get_end_npc());
                body = name.empty() ? "See quest details." : "Talk to " + name;
            }
            quest.objectives = {Text::A11M, Text::LEFT, Text::WHITE, body, static_cast<int16_t>(width - 30)};
            quest.height = quest.title.height() + std::min<int16_t>(80, quest.objectives.height()) + 10;
            if (quest.objectives.height() > 80) quest.height += more.height();
            // Keep the tracker inside its HUD rect even with several long quest names.
            if (!collapsed && position.y() + 30 + body_height + quest.height > area.b()) break;
            buttons[BT_QUEST0 + tracked.size()] = std::make_unique<AreaButton>(
                Point<int16_t>(8, 24 + body_height), Point<int16_t>(width - 16, quest.height - 4));
            body_height += quest.height;
            tracked.push_back(std::move(quest));
        }
        if (collapsed)
        {
            for (auto& button : buttons) button.second->set_active(false);
            refresh_collapsed_text();
            dimension = area.getrb() - area.getlt();
            return;
        }
        if (tracked.empty()) body_height = 25;
        header.change_text("Quests (" + std::to_string(tracked.size()) + ")");
        for (size_t i = 0; i < MAX_TRACKED; ++i) buttons[BT_QUEST0 + i]->set_active(i < tracked.size());
        const auto cell = static_cast<int16_t>(std::min<int>(Constants::ui_pixels(44), area.width() / 4));
        // Resized in place: this runs inside the toggle's own press handler.
        auto& toggle = static_cast<AreaButton&>(*buttons.at(BT_TOGGLE));
        toggle.set_position(Point<int16_t>(area.width() - cell, 0));
        toggle.set_size(Point<int16_t>(cell, HEADER));
        toggle.set_active(true);
        dimension = {area.width(), std::min<int16_t>(area.height(), body_height + 30)};
    }

    void UIQuestTracker::refresh_collapsed_text()
    {
        // Text layout never finishes wrapping to a width narrower than a glyph; skip unusable rects.
        if (area.width() <= MIN_TEXT_WIDTH || popover.width() <= MIN_TEXT_WIDTH) return;
        const auto compact = area.width() <= Constants::ui_pixels(44);
        const auto width = std::max<int16_t>(1, area.width() - 3 * PAD - glyph_expand.width());
        const auto detail_width = std::max<int16_t>(1, popover.width() - 2 * PAD);
        const auto title = tracked.empty() ? "Quests" : tracked.front().title.get_text();
        const auto text = tracked.empty() ? "No quests being tracked." : tracked.front().objectives.get_text();
        const auto progress = tracked.empty() ? "No tracked quests" : text.substr(0, text.find("\\n"));
        summary_title = {Text::A11B, Text::LEFT, Text::YELLOW, compact ? "Quest" : title, width, false};
        summary_progress = {Text::A11M, Text::LEFT, Text::WHITE, compact ? "" : progress, width, false};
        detail_title = {Text::A11B, Text::LEFT, Text::YELLOW, title, detail_width, false};
        details = {Text::A11M, Text::LEFT, Text::WHITE, text, detail_width};
    }
}
