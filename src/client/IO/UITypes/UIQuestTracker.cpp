#include "UIQuestTracker.h"

#include "UIQuestLog.h"
#include "../UI.h"
#include "../Components/QuestText.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"
#include "../../Constants.h"
#include "../../Character/Inventory/Inventory.h"
#include "../../Data/QuestData.h"
#include "../../Gameplay/Stage.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS px: visible chip and button height, chip padding, row height and gap, text inset, chevron size.
        constexpr double CHIP = 24;
        constexpr double CHIP_PAD = 12;
        constexpr double ROW = 40;
        constexpr double ROW_GAP = 2;
        constexpr double INSET = 10;
        constexpr double CHEVRON = 14;

        int16_t px(double css) { return Constants::hud_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        // Tab row height: a 44 px target on touch.
        int16_t tab_height(const Rect& area)
        {
            return std::min(area.height(), px(Constants::touch_first() ? 44 : 28));
        }

        Rect bounding(const Rect& a, const Rect& b)
        {
            if (a.empty()) return b;
            if (b.empty()) return a;
            return {std::min(a.l(), b.l()), std::max(a.r(), b.r()), std::min(a.t(), b.t()), std::max(a.b(), b.b())};
        }
    }

    UIQuestTracker::UIQuestTracker(const Inventory& in_inventory, const Questlog& in_questlog)
        : UIDragElement({}), inventory(in_inventory), questlog(in_questlog),
          tab_label(Text::A12B, Text::LEFT, Text::WHITE, "Quests"),
          empty(Text::A12M, Text::LEFT, Text::WHITE, "No quests being tracked.")
    {
        active = true;
        reanchor();
    }

    void UIQuestTracker::draw(float) const
    {
        if (area.empty()) return;
        const auto tab = UIIcons::centered_square(chip(), px(CHIP));
        const auto label = make_rect(chip().l(), chip().r(), tab.t(), tab.b());
        UIStyle::draw_rounded(label, UIStyle::SLOT_RADIUS, UIStyle::HUD_TAB);
        draw_text_in(tab_label, label, Text::CENTER);
        const auto button = UIIcons::centered_square(toggle(), px(CHIP));
        UIStyle::draw_rounded(button, UIStyle::SLOT_RADIUS, UIStyle::HUD_FILL);
        UIIcons::draw_glyph(open ? UIIcons::Glyph::CHEVRON_UP : UIIcons::Glyph::CHEVRON_DOWN, button, Color::WHITE, true);

        for (size_t i = 0; i < shown_rows(); ++i)
        {
            const auto area_row = row(i);
            UIStyle::draw_fade(area_row, UIStyle::HUD_FILL, 0, 60);
            const auto text = make_rect(area_row.l() + px(INSET), area_row.r() - px(INSET) - px(CHEVRON),
                area_row.t(), area_row.b());
            if (tracked.empty())
            {
                draw_text_in(empty, text, Text::LEFT, UIStyle::NAV_TEXT, true);
                continue;
            }
            if (static_cast<int>(i) == std::max(hover, 0))
                UIStyle::draw_rounded(make_rect(area_row.l(), area_row.l() + px(2), area_row.t(), area_row.b()), 0,
                    UIStyle::ORANGE);
            const int middle = area_row.get_vertical().center();
            draw_text_in(tracked[i].region, make_rect(text.l(), text.r(), area_row.t() + px(3), middle), Text::LEFT,
                UIStyle::NAV_TEXT, true);
            draw_text_in(tracked[i].objective, make_rect(text.l(), text.r(), middle, area_row.b() - px(3)), Text::LEFT,
                Color::WHITE, true);
            UIIcons::draw_glyph_in(UIIcons::Glyph::CHEVRON_RIGHT, UIIcons::centered_square(
                make_rect(text.r(), area_row.r() - px(4), area_row.t(), area_row.b()), px(CHEVRON)), Color::WHITE, true);
        }
    }

    void UIQuestTracker::update()
    {
        reanchor();
        if (stale) rebuild();
        UIElement::update();
    }

    void UIQuestTracker::update_screen(int16_t, int16_t)
    {
        reanchor();
    }

    Rect UIQuestTracker::chip() const
    {
        if (area.empty()) return {};
        return make_rect(area.l(), area.l() + tab_label.width() + 2 * px(CHIP_PAD), area.t(), area.t() + tab_height(area));
    }

    Rect UIQuestTracker::toggle() const
    {
        const auto tab = chip();
        if (tab.empty()) return {};
        const int left = tab.r() + px(4);
        return make_rect(left, left + tab.height(), tab.t(), tab.b());
    }

    Rect UIQuestTracker::row(size_t index) const
    {
        const int top = rows_area.t() + static_cast<int>(index) * (px(ROW) + px(ROW_GAP));
        return make_rect(rows_area.l(), rows_area.r(), top, top + px(ROW));
    }

    size_t UIQuestTracker::shown_rows() const
    {
        if (!open || rows_area.empty()) return 0;
        size_t count = 0;
        while (count < std::max<size_t>(1, tracked.size()) && !row(count).empty() && row(count).b() <= rows_area.b())
            ++count;
        return count;
    }

    int UIQuestTracker::row_at(Point<int16_t> cursorpos) const
    {
        for (size_t i = 0; i < std::min(shown_rows(), tracked.size()); ++i)
            if (row(i).contains(cursorpos)) return static_cast<int>(i);
        return -1;
    }

    Rect UIQuestTracker::get_bounds() const
    {
        const auto rows = shown_rows();
        const auto span = rows > 0 ? make_rect(rows_area.l(), rows_area.r(), rows_area.t(), row(rows - 1).b()) : Rect();
        return bounding(bounding(chip(), toggle()), span);
    }

    bool UIQuestTracker::is_in_range(Point<int16_t> cursorpos) const
    {
        const auto rows = shown_rows();
        return chip().contains(cursorpos) || toggle().contains(cursorpos) ||
            (rows > 0 && make_rect(rows_area.l(), rows_area.r(), rows_area.t(), row(rows - 1).b()).contains(cursorpos));
    }

    UIElement::CursorResult UIQuestTracker::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (!is_in_range(cursorpos)) return {};
        hover = row_at(cursorpos);
        const bool tab = chip().contains(cursorpos) || toggle().contains(cursorpos);
        const auto press = UI::get().get_cursor_press_id();
        if (down && press != last_press)
        {
            last_press = press;
            if (tab) open = !open;
            else if (hover >= 0) open_journal(tracked[hover].qid);
        }
        if (!tab && hover < 0) return {Cursor::IDLE, true};
        return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIQuestTracker::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        hover = -1;
        return UIDragElement::remove_window_cursor(down, cursorpos);
    }

    UIElement::Type UIQuestTracker::get_type() const { return TYPE; }

    void UIQuestTracker::reanchor()
    {
        const auto layout = UnifiedHudLayout::current();
        if (layout.quest_collapsed != forced)
        {
            forced = layout.quest_collapsed;
            open = !forced;
        }
        const int below = layout.quest.t() + tab_height(layout.quest) + px(4);
        const auto rows = forced ? layout.quest_panel : make_rect(layout.quest.l(), layout.quest.r(), below, layout.quest.b());
        if (area == layout.quest && rows_area == rows) return;
        area = layout.quest;
        rows_area = rows;
        dragarea = {};
        position = area.getlt();
        stale = true;
    }

    void UIQuestTracker::refresh()
    {
        stale = true;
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

    void UIQuestTracker::open_journal(int16_t qid) const
    {
        if (!UI::get().get_element<UIQuestLog>())
        {
            auto& player = Stage::get().get_player();
            UI::get().emplace<UIQuestLog>(player.get_stats(), player.get_inventory(), player.get_quests(),
                &player.get_look());
        }
        if (auto journal = UI::get().get_element<UIQuestLog>())
        {
            if (!journal->is_active()) journal->toggle_active();
            journal->show_quest(qid);
        }
    }

    void UIQuestTracker::rebuild()
    {
        stale = false;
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

        const auto width = static_cast<int16_t>(rows_area.width() - 2 * px(INSET) - px(CHEVRON));
        fit_text(empty, width);
        for (int16_t qid : ids)
        {
            if (tracked.size() == MAX_TRACKED) break;
            const auto& data = QuestData::get(qid);
            const auto category = QuestText::category(qid);
            Row quest{qid, {Text::A11M, Text::LEFT, Text::WHITE, category == "Other" ? data.get_name() :
                category + " - " + data.get_name(), 0, false}, {}};

            // The first unfinished requirement, then the NPC that completes the quest.
            std::string objective;
            const auto& mobs = data.get_mob_requirements();
            for (size_t i = 0; i < mobs.size() && objective.empty(); ++i)
                if (const auto done = questlog.get_mob_progress(qid, i); done < mobs[i].count)
                    objective = QuestText::mob_name(mobs[i].id) + " " + std::to_string(done) + "/" +
                        std::to_string(mobs[i].count);
            for (const auto& item : data.get_item_requirements())
                if (const auto held = inventory.count_items(item.id); objective.empty() && held < item.count)
                    objective = QuestText::item_name(item.id) + " " + std::to_string(held) + "/" +
                        std::to_string(item.count);
            if (objective.empty())
            {
                const auto npc = QuestText::npc_name(data.get_end_npc());
                objective = npc.empty() ? "See quest details." : "Talk to " + npc;
            }
            quest.objective = {Text::A12M, Text::LEFT, Text::WHITE, objective, 0, false};
            fit_text(quest.region, width);
            fit_text(quest.objective, width);
            tracked.push_back(std::move(quest));
        }
        hover = -1;
    }
}
