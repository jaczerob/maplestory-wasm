#ifdef KITTY_TYPED_GAME
#include "UIGuild.h"
#include "UIGuildParts.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Net/Guild.h"
#include "../../Net/SocialState.h"
#include "../../Util/Misc.h"
#include "../../Util/UtcDate.h"

#include <algorithm>

// The Guild panel's Board tab: the thread list, an opened thread with its replies, and the post editor.
namespace jrc
{
    using namespace guild_ui;

    namespace
    {
        std::string author(const char* name)
        {
            const auto text = str(name);
            return text.empty() ? "Unknown" : text;
        }

        int32_t page_count(int32_t total, int32_t per_page) { return std::max(1, (total + per_page - 1) / per_page); }

        UIGuild::Post thread_post(const kitty_game_v1_GuildBbsThread& thread, bool notice)
        {
            const auto replies = thread.reply_count == 1 ? "1 reply" : std::to_string(thread.reply_count) + " replies";
            return {thread.local_thread_id, thread.author_id, str(thread.title), std::string(notice ? "Notice - " : "") +
                author(thread.author_name) + " - " + utc_date(thread.timestamp_unix_ms) + " - " + replies,
                thread.icon, notice};
        }
    }

    // A new page replaces the cards: a thread with its replies, else the list with the notice first.
    void UIGuild::sync_board()
    {
        const auto& state = game::SocialState::get();
        board_seen = state.board_revision();
        board_posts.clear();
        picked = -1;
        board_scroll.reset();
        if (!state.has_board())
        {
            view = BoardView::LIST;
            return layout_content();
        }
        const auto& board = state.board();
        if (board.has_opened)
        {
            view = BoardView::THREAD;
            const auto& thread = board.opened;
            opened_post = {thread.local_thread_id, thread.author_id, str(thread.title),
                author(thread.author_name) + " - " + utc_date(thread.timestamp_unix_ms), thread.icon,
                thread.local_thread_id == 0};
            opened_body.change_text(str(thread.body));
            reply_page = board.reply_page_index;
            reply_pages = page_count(board.total_replies, guild::BBS_REPLY_PAGE);
            for (pb_size_t i = 0; i < board.replies_count; ++i)
            {
                const auto& r = board.replies[i];
                board_posts.push_back({r.reply_id, r.author_id, author(r.author_name) + " - " + utc_date(r.timestamp_unix_ms),
                    str(r.text), -1, false});
            }
        }
        else
        {
            view = BoardView::LIST;
            list_page = board.page_index;
            pages = page_count(board.total_threads, guild::BBS_PAGE);
            if (board.has_notice) board_posts.push_back(thread_post(board.notice, true));
            for (pb_size_t i = 0; i < board.threads_count; ++i) board_posts.push_back(thread_post(board.threads[i], false));
        }
        layout_content();
    }

    void UIGuild::compose(bool edit)
    {
        if (edit && !guild::may_moderate(guild_state(), opened_post.author)) return;
        view = BoardView::COMPOSE;
        editing = edit ? opened_post.id : -1;
        post_title.set_text(edit ? opened_post.title : "");
        post_body.set_text(edit ? opened_body.get_text() : "");
        compose_icon = edit ? opened_post.icon : guild::BBS_ICONS[0];
        compose_notice = false;
        panel_button(buttons.at(BT_SUBMIT_POST)).set_label(edit ? "Save" : "Post");
        release_focus();
        layout_content();
    }

    void UIGuild::post()
    {
        const auto title = string_format::trim(post_title.text()), body = string_format::trim(post_body.text());
        if (title.empty()) return refuse("Enter a title.");
        if (body.empty()) return refuse("Enter a message.");
        const bool notice = compose_notice && guild::may_edit_notice(guild_state());
        sent(editing >= 0 ? guild::bbs_edit(editing, title, body, compose_icon) :
            guild::bbs_post(title, body, compose_icon, notice));
    }

    void UIGuild::reply()
    {
        if (view != BoardView::THREAD) return;
        const auto text = string_format::trim(reply_field.text());
        if (text.empty()) return refuse("Enter a reply.");
        sent(guild::bbs_reply(opened_post.id, text));
        reply_field.set_text("");
    }

    const Texture* UIGuild::icon_art(int32_t icon) const
    {
        if (icon >= 0 && icon < static_cast<int32_t>(basic_icons.size())) return &basic_icons[icon];
        if (icon >= 100 && icon < 100 + static_cast<int32_t>(cash_icons.size())) return &cash_icons[icon - 100];
        return nullptr;
    }

    Rectangle<int16_t> UIGuild::post_rect(size_t slot) const
    {
        const int top = board_list.t() + static_cast<int>(slot) * (px(CARD) + px(CARD_GAP));
        return make_rect(board_list.l(), board_list.r() - px(BAR) - px(CARD_GAP), top, top + px(CARD));
    }

    void UIGuild::layout_board()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP), footer = area.b() - target;
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto footer_row = make_rect(area.l(), area.r(), footer, area.b());
        const auto region = make_rect(area.l(), area.r(), area.t(), note_area.t() - gap);
        const auto& guild = guild_state();
        thread_band = body_area = icon_row = board_list = {};

        if (view == BoardView::COMPOSE)
        {
            post_title.place(make_rect(region.l(), region.r(), region.t(), region.t() + target), position);
            post_body.place(make_rect(region.l(), region.r(), region.t() + target + gap, region.t() + 2 * target + gap),
                position);
            icon_row = make_rect(region.l(), region.r(), region.t() + 2 * (target + gap), region.t() + 3 * target + 2 * gap);
            int left = icon_row.l() + px(48);
            for (size_t i = 0; i < guild::BBS_ICONS.size(); ++i)
            {
                auto& icon = panel_button(buttons.at(BT_ICON + i));
                icon.set_active(true);
                icon.set_selected(compose_icon == guild::BBS_ICONS[i]);
                icon.set_area(rel(make_rect(left, left + target, icon_row.t(), icon_row.b())));
                left += target + gap;
            }
            // The board notice is a new post's option for the leader and jr. masters.
            const bool notice = editing < 0 && guild::may_edit_notice(guild);
            buttons.at(BT_POST_NOTICE)->set_active(notice);
            panel_button(buttons.at(BT_POST_NOTICE)).set_selected(compose_notice);
            if (notice)
                PanelButton::place_row({&panel_button(buttons.at(BT_POST_NOTICE))}, rel(icon_row));
            for (const uint16_t id : {BT_SUBMIT_POST, BT_CANCEL_POST}) buttons.at(id)->set_active(true);
            PanelButton::place_row({&panel_button(buttons.at(BT_SUBMIT_POST)), &panel_button(buttons.at(BT_CANCEL_POST))},
                rel(footer_row));
            return;
        }

        std::vector<PanelButton*> right;
        int footer_left = area.l();
        const auto pager = [&](bool shown, int32_t page, int32_t count) {
            buttons.at(BT_PREV)->set_active(shown);
            buttons.at(BT_NEXT)->set_active(shown);
            page_label.change_text(shown ? "Page " + std::to_string(page + 1) + " / " + std::to_string(count) : "");
            if (!shown) return;
            panel_button(buttons.at(BT_PREV)).set_enabled(page > 0);
            panel_button(buttons.at(BT_NEXT)).set_enabled(page + 1 < count);
            right.push_back(&panel_button(buttons.at(BT_NEXT)));
            right.push_back(&panel_button(buttons.at(BT_PREV)));
        };

        if (view == BoardView::THREAD)
        {
            // The band holds the title and author over the wrapped body, with Edit and Delete for moderators.
            const int width = region.width() - 2 * px(PAD);
            opened_body = Text(Text::A12M, Text::LEFT, Text::WHITE, opened_body.get_text(), static_cast<uint16_t>(std::max(1, width)));
            const int body_height = std::min<int>(opened_body.height(), region.height() / 2 - 2 * px(LINE) - 2 * px(PAD));
            thread_band = make_rect(region.l(), region.r(), region.t(), region.t() + 2 * px(PAD) + 2 * px(LINE) +
                std::max(0, body_height));
            body_area = make_rect(thread_band.l() + px(PAD), thread_band.r() - px(PAD), thread_band.t() + px(PAD) + 2 * px(LINE),
                thread_band.b() - px(PAD));
            const bool moderate = guild::may_moderate(guild, opened_post.author);
            int title_right = thread_band.r() - px(PAD);
            if (moderate)
            {
                buttons.at(BT_EDIT_POST)->set_active(true);
                buttons.at(BT_DELETE_POST)->set_active(true);
                const auto actions = make_rect(thread_band.l(), thread_band.r() - px(PAD), thread_band.t() + px(PAD) / 2,
                    thread_band.t() + px(PAD) / 2 + target);
                title_right = position.x() + PanelButton::place_row({&panel_button(buttons.at(BT_DELETE_POST)),
                    &panel_button(buttons.at(BT_EDIT_POST))}, rel(actions)) - gap;
            }
            opened_title.change_text(opened_post.title);
            opened_detail.change_text(opened_post.detail);
            fit_text(opened_title, static_cast<int16_t>(title_right - thread_band.l() - px(PAD)));
            fit_text(opened_detail, static_cast<int16_t>(title_right - thread_band.l() - px(PAD)));
            board_list = make_rect(region.l(), region.r(), thread_band.b() + gap, region.b());

            buttons.at(BT_BACK)->set_active(true);
            buttons.at(BT_REPLY)->set_active(true);
            right.push_back(&panel_button(buttons.at(BT_BACK)));
            pager(reply_pages > 1, reply_page, reply_pages);
            board_empty.change_text("No replies yet.");
        }
        else
        {
            board_list = region;
            buttons.at(BT_NEW_POST)->set_active(true);
            right.push_back(&panel_button(buttons.at(BT_NEW_POST)));
            pager(true, list_page, pages);
            board_empty.change_text(game::SocialState::get().has_board() ? "No threads yet." : "Loading the board...");
        }
        const int used = PanelButton::place_row(right, rel(footer_row)) + position.x();
        if (view == BoardView::THREAD)
        {
            auto& send = panel_button(buttons.at(BT_REPLY));
            const int field = std::max(0, used - gap - footer_left - send.natural_width() - gap);
            reply_field.place(make_rect(footer_left, footer_left + field, footer, area.b()), position);
            send.set_area(rel(make_rect(footer_left + field + gap, footer_left + field + gap + send.natural_width(), footer,
                area.b())));
        }

        // Cards: visible slots, the scroll bar, card text fitted beside the icon, and Delete on a selected reply.
        post_slots = static_cast<size_t>(std::max(1, (board_list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        board_scroll.set_area(make_rect(board_list.r() - px(BAR), board_list.r(), board_list.t(),
            board_list.t() + static_cast<int>(post_slots) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        board_scroll.set_extent(board_posts.size(), post_slots);
        auto& remove = panel_button(buttons.at(BT_DELETE_REPLY));
        const int16_t text_width = static_cast<int16_t>(post_rect(0).width() - 3 * px(PAD) - px(ICON) -
            (view == BoardView::THREAD ? remove.natural_width() + px(GAP) : 0));
        post_views.clear();
        for (const auto& card : board_posts)
        {
            std::array<Text, 2> lines{Text(Text::A12B, Text::LEFT, Text::WHITE, card.title),
                Text(Text::A11M, Text::LEFT, Text::WHITE, card.detail)};
            for (auto& line : lines) fit_text(line, text_width);
            post_views.push_back(std::move(lines));
        }
        const int slot = picked - static_cast<int>(board_scroll.first());
        if (view == BoardView::THREAD && picked >= 0 && slot >= 0 && slot < static_cast<int>(post_slots) &&
            guild::may_moderate(guild, board_posts[picked].author))
        {
            const auto card = post_rect(static_cast<size_t>(slot));
            const int inset = (px(CARD) - target) / 2;
            remove.set_active(true);
            PanelButton::place_row({&remove}, rel(make_rect(card.l() + px(PAD), card.r() - px(PAD), card.t() + inset,
                card.b() - inset)));
        }
    }

    void UIGuild::draw_cards() const
    {
        const auto& cards = board_posts;
        const int line = px(LINE);
        for (size_t slot = 0; slot < post_slots && board_scroll.first() + slot < cards.size(); ++slot)
        {
            const size_t index = board_scroll.first() + slot;
            const auto card = post_rect(slot);
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);
            const int y = card.t() + (card.height() - 2 * line) / 2;
            if (const auto* icon = icon_art(cards[index].icon); icon && icon->is_valid())
                icon->draw(DrawArgument(Point<int16_t>(card.l() + px(PAD), card.t() + (card.height() - icon->height()) / 2) +
                    icon->get_origin()));
            const int left = card.l() + 2 * px(PAD) + px(ICON);
            draw_text_in(post_views[index][0], make_rect(left, card.r() - px(PAD), y, y + line), Text::LEFT,
                cards[index].notice ? UIStyle::ORANGE : UIStyle::TEXT);
            draw_text_in(post_views[index][1], make_rect(left, card.r() - px(PAD), y + line, y + 2 * line), Text::LEFT,
                UIStyle::TEXT_MUTED);
            if (static_cast<int>(index) == picked) UIStyle::draw_outline(card, UIStyle::CARD_RADIUS, px(2), UIStyle::ORANGE);
        }
    }

    void UIGuild::draw_board() const
    {
        if (view == BoardView::COMPOSE)
        {
            post_title.draw(position);
            post_body.draw(position);
            draw_text_in(icon_label, icon_row, Text::LEFT, UIStyle::TEXT);
            if (buttons.at(BT_POST_NOTICE)->is_active())
            {
                const auto toggle = buttons.at(BT_POST_NOTICE)->bounds(position);
                draw_text_in(notice_label, make_rect(toggle.l() - px(GAP) - notice_label.width(), toggle.l(), icon_row.t(),
                    icon_row.b()), Text::LEFT, UIStyle::TEXT);
            }
            return;
        }
        if (view == BoardView::THREAD)
        {
            UIStyle::draw_rounded(thread_band, UIStyle::CARD_RADIUS, UIStyle::CARD);
            const int line = px(LINE), top = thread_band.t() + px(PAD);
            draw_text_in(opened_title, make_rect(thread_band.l() + px(PAD), thread_band.r(), top, top + line), Text::LEFT,
                opened_post.notice ? UIStyle::ORANGE : UIStyle::TEXT);
            draw_text_in(opened_detail, make_rect(thread_band.l() + px(PAD), thread_band.r(), top + line, top + 2 * line),
                Text::LEFT, UIStyle::TEXT_MUTED);
            if (!body_area.empty())
            {
                const Point<int16_t> at(body_area.l(), centred_top(opened_body.metrics(), body_area.t(), px(LINE)));
                opened_body.draw_clipped(DrawArgument(at, UIStyle::TEXT), body_area.get_vertical());
            }
            reply_field.draw(position);
        }
        draw_cards();
        board_scroll.draw();
        if (board_posts.empty()) draw_text_in(board_empty, board_list, Text::CENTER, UIStyle::TEXT_MUTED);
        const auto prev = buttons.at(BT_PREV)->bounds(position);
        if (buttons.at(BT_PREV)->is_active())
            draw_text_in(page_label, make_rect(content().l(), prev.l() - px(GAP), prev.t(), prev.b()), Text::RIGHT,
                UIStyle::TEXT_MUTED);
    }

    UIElement::CursorResult UIGuild::board_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (view == BoardView::COMPOSE) return UIPanel::send_window_cursor(down, cursorpos);
        if (board_scroll.cursor(cursorpos, down))
        {
            layout_board();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        if (buttons.at(BT_DELETE_REPLY)->is_active() && buttons.at(BT_DELETE_REPLY)->bounds(position).contains(cursorpos))
            return UIPanel::send_window_cursor(down, cursorpos);
        for (size_t slot = 0; slot < post_slots && board_scroll.first() + slot < board_posts.size(); ++slot)
        {
            if (!post_rect(slot).contains(cursorpos)) continue;
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && press != row_press)
            {
                row_press = press;
                const auto index = static_cast<int>(board_scroll.first() + slot);
                if (view == BoardView::LIST) sent(guild::bbs_read(board_posts[index].id, 0));
                else picked = index;
                layout_board();
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }
}
#endif
