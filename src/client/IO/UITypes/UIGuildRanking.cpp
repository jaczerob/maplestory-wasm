#include "UIGuildRanking.h"

#include "../Components/TextFit.h"
#include "../../Constants.h"

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double PAD = 12;
        // Inset of an emblem inside its icon well.
        constexpr double MARK_INSET = 6;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rectangle<int16_t> inset(const Rectangle<int16_t>& rect, int by)
        {
            if (rect.width() <= 2 * by || rect.height() <= 2 * by) return {};
            return {static_cast<int16_t>(rect.l() + by), static_cast<int16_t>(rect.r() - by),
                static_cast<int16_t>(rect.t() + by), static_cast<int16_t>(rect.b() - by)};
        }
    }

    UIGuildRanking::UIGuildRanking(std::vector<guild::RankedGuild> guilds)
        : UIPanel("Guild Ranking"), shown(std::move(guilds)),
          empty_text(Text::A12M, Text::CENTER, Text::WHITE, "No guilds are ranked yet.")
    {
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIGuildRanking::update()
    {
        UIPanel::update();
        if (!rows_stale) return;
        rows_stale = false;
        std::vector<PanelList::Row> rows;
        marks.clear();
        for (size_t i = 0; i < shown.size(); ++i)
        {
            PanelList::Row row;
            row.tag = "#" + std::to_string(i + 1);
            row.name = shown[i].name;
            row.detail = std::to_string(shown[i].points) + (shown[i].points == 1 ? " point" : " points");
            rows.push_back(std::move(row));
            marks.emplace_back(shown[i].emblem);
        }
        list.set_rows(rows);
    }

    void UIGuildRanking::layout_content()
    {
        const auto area = body();
        const int pad = px(PAD);
        list.set_area({static_cast<int16_t>(area.l() + pad), static_cast<int16_t>(area.r() - pad),
            static_cast<int16_t>(area.t() + pad), static_cast<int16_t>(area.b() - pad)});
    }

    void UIGuildRanking::draw_content(float) const
    {
        if (shown.empty())
        {
            draw_text_in(empty_text, body(), Text::CENTER, UIStyle::TEXT_MUTED);
            return;
        }
        list.draw();
        for (size_t i = 0; i < marks.size(); ++i)
            if (const auto well = inset(list.icon_bounds(i), px(MARK_INSET)); !well.empty()) marks[i].draw(well);
    }

    UIElement::CursorResult UIGuildRanking::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        if (list.cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIGuildRanking::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (list.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIGuildRanking::send_scroll(double yoffset)
    {
        if (body().contains(last_cursor)) list.scroll_wheel(yoffset);
    }
}
