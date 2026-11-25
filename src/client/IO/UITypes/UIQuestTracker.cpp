#include "UIQuestTracker.h"

#include "UIQuestLog.h"
#include "UIMiniMap.h"
#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/MapleButton.h"
#include "../Components/QuestText.h"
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
        : UIDragElement({PANEL_WIDTH, 25}), inventory(in_inventory), questlog(in_questlog),
          screen_width(Constants::viewwidth()), screen_height(Constants::viewheight())
    {
        auto art = nl::nx::ui["UIWindow.img"]["QuestAlarm"];
        top = art["backgrndmax"];
        center = art["backgrndcenter"];
        bottom = art["backgrndbottom"];
        header = {Text::A11B, Text::LEFT, Text::DARKGREY};
        empty = {Text::A11M, Text::LEFT, Text::WHITE, "No quests being tracked.", 200, false};
        more = {Text::A11M, Text::LEFT, Text::YELLOW, "Click title for all objectives.", 200, false};
        buttons[BT_JOURNAL] = std::make_unique<MapleButton>(art["BtQ"], 7, 5);
        buttons[BT_AUTO] = std::make_unique<MapleButton>(art["BtAuto"], 174, 5);
        buttons[BT_MIN] = std::make_unique<MapleButton>(nl::nx::ui["Basic.img"]["BtMin"], 202, 5);
        buttons[BT_MAX] = std::make_unique<MapleButton>(nl::nx::ui["Basic.img"]["BtMax"], 202, 5);
        for (size_t i = 0; i < MAX_TRACKED; ++i)
            buttons[BT_QUEST0 + i] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>(PANEL_WIDTH - 16, 18));
        active = true;
        classic_position = position;
        const auto saved = Setting<PosQUESTHELPER>::get().load();
        if (saved.x() < 0)
            classic_position = {static_cast<int16_t>(std::max(0, screen_width - PANEL_WIDTH - RIGHT_MARGIN)), TOP_MARGIN};
        else if (Constants::touch_first() && saved.y() >= 0)
            classic_position = saved;
        set_default_position(classic_position);
        if (Constants::touch_first()) position = classic_position;
        reanchor();
        refresh();
    }

    void UIQuestTracker::draw(float inter) const
    {
        if (Constants::touch_first())
        {
            draw_touch();
            return;
        }
        top.draw(DrawArgument(position, Point<int16_t>(panel_width(), top.height())));
        header.draw(position + Point<int16_t>(24, 3));
        if (!minimized)
        {
            // The original frame is translucent; provide enough contrast on
            // bright maps without altering the bundled artwork.
            const bool modern = hud_style() == HudStyle::MODERN;
            ColorBox(panel_width() - 2, body_height, Geometry::BLACK, modern ? 0.15f : 0.7f)
                .draw(position + Point<int16_t>(1, 25));
            center.draw(DrawArgument(position + Point<int16_t>(0, 25), Point<int16_t>(panel_width(), body_height)) +
                (modern ? 0.45f : 1.0f));
            bottom.draw(DrawArgument(position + Point<int16_t>(0, 25 + body_height),
                Point<int16_t>(panel_width(), bottom.height())));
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
        }
        draw_buttons(inter);
    }

    Rectangle<int16_t> UIQuestTracker::touch_journal_button() const
    {
        const auto panel = TouchHudLayout::current().quest_panel;
        const int16_t target = Constants::ui_pixels(44);
        if (panel.width() < target || panel.height() < target) return {};
        return {panel.l(), panel.r(), panel.t(), static_cast<int16_t>(panel.t() + target)};
    }

    void UIQuestTracker::draw_touch() const
    {
        const auto layout = TouchHudLayout::current();
        const auto draw_in = [](const Texture& texture, const Rectangle<int16_t>& bounds) {
            texture.draw(DrawArgument(bounds.getlt() + texture.get_origin(),
                bounds.getrb() - bounds.getlt()).with_clip(bounds));
        };
        const auto summary = layout.quest;
        if (summary.empty()) return;
        draw_in(top, summary);
        const int16_t label_height = touch_progress.empty() ? summary.height() : summary.height() / 2;
        const auto split = static_cast<int16_t>(summary.t() + label_height);
        const auto x = static_cast<int16_t>(summary.l() + 6);
        touch_title.draw_clipped({x, static_cast<int16_t>(summary.t() +
            std::max<int16_t>(0, label_height - touch_title.height()) / 2)}, {summary.t(), split});
        if (!touch_progress.empty())
            touch_progress.draw_clipped({x, split}, {split, summary.b()});

        const auto journal = touch_journal_button();
        if (!touch_expanded || journal.empty()) return;
        const auto panel = layout.quest_panel;
        ColorBox(panel.width(), panel.height(), Geometry::BLACK, 0.75f).draw(panel.getlt());
        draw_in(top, journal);
        touch_detail_title.draw_clipped({static_cast<int16_t>(panel.l() + 6),
            static_cast<int16_t>(journal.get_vertical().center() - touch_detail_title.height() / 2)},
            {journal.t(), journal.b()});
        if (journal.b() >= panel.b()) return;
        touch_details.draw_clipped({static_cast<int16_t>(panel.l() + 6), journal.b()},
            {journal.b(), panel.b()});
    }

    void UIQuestTracker::update()
    {
        const auto previous = position;
        const auto previous_style = layout_style;
        const bool profile_changed = touch_layout != Constants::touch_first();
        reanchor();
        if (profile_changed || previous != position || previous_style != layout_style) refresh();
        UIElement::update();
    }

    void UIQuestTracker::update_screen(int16_t width, int16_t height)
    {
        screen_width = width;
        screen_height = height;
        reanchor();
        refresh();
    }

    bool UIQuestTracker::is_in_range(Point<int16_t> cursorpos) const
    {
        if (Constants::touch_first())
        {
            const auto layout = TouchHudLayout::current();
            return layout.quest.contains(cursorpos) ||
                (touch_expanded && !touch_journal_button().empty() && layout.quest_panel.contains(cursorpos));
        }
        if (in_drag_area(cursorpos)) return true;
        // Objective text still lets gameplay clicks through.
        for (const auto& button : buttons)
            if (button.second->is_active() && button.second->bounds(position).contains(cursorpos)) return true;
        return false;
    }

    Rectangle<int16_t> UIQuestTracker::get_bounds() const
    {
        if (!Constants::touch_first()) return UIWindow::get_bounds();
        const auto layout = TouchHudLayout::current();
        if (!touch_expanded || touch_journal_button().empty()) return layout.quest;
        return {layout.quest.l(), std::max(layout.quest.r(), layout.quest_panel.r()),
            layout.quest.t(), layout.quest_panel.b()};
    }

    UIElement::CursorResult UIQuestTracker::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!Constants::touch_first()) return UIWindow::send_window_cursor(down, cursorpos);
        const bool summary = TouchHudLayout::current().quest.contains(cursorpos);
        const auto journal = touch_journal_button();
        const bool open_details = touch_expanded && journal.contains(cursorpos);
        const auto press = UI::get().get_cursor_press_id();
        if (down && (summary || open_details) && press != touch_press)
        {
            touch_press = press;
            if (open_details || journal.empty()) open_journal(tracked.empty() ? -1 : tracked.front().qid);
            else touch_expanded = !touch_expanded;
        }
        return {summary || open_details ? Cursor::CANCLICK : Cursor::IDLE, is_in_range(cursorpos)};
    }

    UIElement::Type UIQuestTracker::get_type() const { return TYPE; }

    int16_t UIQuestTracker::panel_width() const
    {
        return hud_style() == HudStyle::MODERN ? UIHudLayout::RIGHT_PANEL_WIDTH : PANEL_WIDTH;
    }

    void UIQuestTracker::reanchor()
    {
        touch_layout = Constants::touch_first();
        if (touch_layout)
        {
            dragarea = {};
            return;
        }

        const auto style = hud_style();
        if (style != layout_style)
        {
            if (style == HudStyle::MODERN)
            {
                if (position != Point<int16_t>()) classic_position = position;
                classic_minimized = minimized;
                minimized = false;
            }
            else
            {
                position = classic_position;
                minimized = classic_minimized;
            }
            layout_style = style;
        }
        if (style == HudStyle::MODERN)
        {
            const auto usable = Constants::usable_ui();
            dragarea = {};
            int16_t y = static_cast<int16_t>(usable.t() + 8);
            if (auto minimap = UI::get().get_element<UIMiniMap>(); minimap && minimap->is_active())
                y = static_cast<int16_t>(minimap->get_bounds().b() + 4);
            position = {static_cast<int16_t>(std::max<int>(usable.l() + 8,
                std::min<int>(screen_width, usable.r()) - panel_width() - RIGHT_MARGIN)),
                static_cast<int16_t>(std::clamp<int>(y, usable.t(), std::max<int>(usable.t(), usable.b() - 27)))};
        }
        else
        {
            const auto usable = Constants::usable_ui();
            dragarea = {PANEL_WIDTH, 25};
            set_default_position({static_cast<int16_t>(std::max<int>(usable.l(),
                std::min<int>(screen_width, usable.r()) - panel_width() - RIGHT_MARGIN)),
                static_cast<int16_t>(usable.t() + TOP_MARGIN)});
        }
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
        minimized = false;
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
            journal->makeactive();
            if (qid >= 0) journal->show_quest(qid);
        }
    }

    Button::State UIQuestTracker::button_pressed(uint16_t id)
    {
        if (id == BT_JOURNAL) open_journal(-1);
        else if (id == BT_AUTO)
        {
            preferred.clear();
            excluded.clear();
            minimized = false;
            refresh();
        }
        else if (id == BT_MIN || id == BT_MAX)
        {
            minimized = id == BT_MIN;
            refresh();
        }
        else if (id >= BT_QUEST0 && id - BT_QUEST0 < tracked.size())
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
        body_height = 3;
        for (int16_t qid : ids)
        {
            if (tracked.size() == MAX_TRACKED) break;
            const auto& data = QuestData::get(qid);
            TrackedQuest quest;
            quest.qid = qid;
            quest.title = {Text::A11B, Text::LEFT, Text::YELLOW, data.get_name(), static_cast<int16_t>(panel_width() - 20), false};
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
            quest.objectives = {Text::A11M, Text::LEFT, Text::WHITE, body, static_cast<int16_t>(panel_width() - 30)};
            quest.height = quest.title.height() + std::min<int16_t>(80, quest.objectives.height()) + 10;
            if (quest.objectives.height() > 80) quest.height += more.height();
            // Keep the helper above the HUD even with several long quest names.
            const int bottom = std::min<int>(screen_height - 85, Constants::usable_ui().b() - 75);
            if (!touch_layout && position.y() + 30 + body_height + quest.height > bottom) break;
            buttons[BT_QUEST0 + tracked.size()] = std::make_unique<AreaButton>(
                Point<int16_t>(8, 24 + body_height), Point<int16_t>(panel_width() - 16, quest.title.height() + 3));
            body_height += quest.height;
            tracked.push_back(std::move(quest));
        }
        if (touch_layout)
        {
            for (auto& button : buttons) button.second->set_active(false);
            refresh_touch_text();
            return;
        }
        if (tracked.empty()) body_height = 25;
        header.change_text("Quest Helper (" + std::to_string(tracked.size()) + ")");
        const bool classic = hud_style() == HudStyle::CLASSIC;
        buttons[BT_JOURNAL]->set_active(classic);
        buttons[BT_AUTO]->set_active(classic);
        buttons[BT_MIN]->set_active(!minimized);
        buttons[BT_MAX]->set_active(minimized);
        if (!classic)
            for (auto id : {BT_MIN, BT_MAX}) buttons[id]->set_active(false);
        for (size_t i = 0; i < MAX_TRACKED; ++i) buttons[BT_QUEST0 + i]->set_active(!minimized && i < tracked.size());
        dimension = {panel_width(), static_cast<int16_t>(minimized ? 25 : body_height + 30)};
        keep_on_screen();
    }

    void UIQuestTracker::refresh_touch_text()
    {
        const auto layout = TouchHudLayout::current();
        const auto compact = layout.quest.width() <= Constants::ui_pixels(44);
        const auto width = std::max<int16_t>(1, layout.quest.width() - 12);
        const auto detail_width = std::max<int16_t>(1, layout.quest_panel.width() - 12);
        const auto title = tracked.empty() ? "Quests" : tracked.front().title.get_text();
        const auto details = tracked.empty() ? "No quests being tracked." : tracked.front().objectives.get_text();
        const auto progress = tracked.empty() ? "No tracked quests" : details.substr(0, details.find("\\n"));
        touch_title = {Text::A11B, Text::LEFT, Text::DARKGREY, compact ? "Quest" : title, width, false};
        touch_progress = {Text::A11M, Text::LEFT, Text::DARKGREY, compact ? "" : progress, width, false};
        touch_detail_title = {Text::A11B, Text::LEFT, Text::DARKGREY, title, detail_width, false};
        touch_details = {Text::A11M, Text::LEFT, Text::WHITE, details, detail_width};
    }
}
