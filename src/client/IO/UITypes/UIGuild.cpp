#ifdef KITTY_TYPED_GAME
#include "UIGuild.h"
#include "UIGuildParts.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Net/Guild.h"
#include "../../Net/SocialState.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    using namespace guild_ui;

    namespace
    {
        // A command sent from a confirmation dialog, noted in the Guild panel if it is still there.
        void confirmed(uint64_t request)
        {
            if (auto window = UI::get().get_element<UIGuild>()) window->sent(request);
        }
    }

    UIGuild::UIGuild()
        : UIPanel("Guild", {"Members", "Board", "Settings"}), name_field(13, "Guild name"),
          guild_name(Text::A12B, Text::LEFT, Text::WHITE), notice(Text::A11M, Text::LEFT, Text::WHITE),
          empty_text(Text::A12M, Text::LEFT, Text::WHITE, "You are not in a guild."),
          note(Text::A12M, Text::LEFT, Text::WHITE), header_note(Text::A12M, Text::LEFT, Text::WHITE),
          opened_title(Text::A12B, Text::LEFT, Text::WHITE), opened_detail(Text::A11M, Text::LEFT, Text::WHITE),
          opened_body(Text::A12M, Text::LEFT, Text::WHITE), page_label(Text::A12M, Text::LEFT, Text::WHITE),
          board_empty(Text::A12M, Text::LEFT, Text::WHITE), icon_label(Text::A12M, Text::LEFT, Text::WHITE, "Icon"),
          notice_label(Text::A12M, Text::LEFT, Text::WHITE, "Post as the guild notice"), post_title(guild::POST_TITLE_LIMIT, "Title"),
          post_body(guild::POST_BODY_LIMIT, "Message"), reply_field(guild::REPLY_LIMIT, "Reply"),
          sections({"Notice", "Titles", "Emblem", "Guild"}), notice_field(guild::NOTICE_LIMIT, "Guild notice"),
          capacity_line(Text::A12M, Text::LEFT, Text::WHITE), disband_line(Text::A12M, Text::LEFT, Text::WHITE,
              "Disbanding deletes the guild and its board.")
    {
        const auto add = [this](uint16_t id, const std::string& label, PanelButton::Variant variant = PanelButton::PRIMARY,
            PanelButton::Shape shape = PanelButton::BUTTON) {
            buttons[id] = std::make_unique<PanelButton>(shape, label, variant);
        };
        add(BT_CREATE, "Create");
        add(BT_INVITE, "Invite");
        add(BT_LEAVE, "Leave", PanelButton::SECONDARY);
        add(BT_ACCEPT, "Accept");
        add(BT_DECLINE, "Decline", PanelButton::SECONDARY);
        add(BT_PROMOTE, "Promote", PanelButton::SECONDARY);
        add(BT_DEMOTE, "Demote", PanelButton::SECONDARY);
        add(BT_EXPEL, "Expel", PanelButton::TERTIARY);
        add(BT_NEW_POST, "New Post");
        add(BT_PREV, "Prev", PanelButton::SECONDARY);
        add(BT_NEXT, "Next", PanelButton::SECONDARY);
        add(BT_BACK, "Back", PanelButton::SECONDARY);
        add(BT_EDIT_POST, "Edit", PanelButton::SECONDARY);
        add(BT_DELETE_POST, "Delete", PanelButton::TERTIARY);
        add(BT_REPLY, "Reply");
        add(BT_DELETE_REPLY, "Delete", PanelButton::TERTIARY);
        add(BT_SUBMIT_POST, "Post");
        add(BT_CANCEL_POST, "Cancel", PanelButton::SECONDARY);
        add(BT_POST_NOTICE, "", PanelButton::PRIMARY, PanelButton::TOGGLE);
        for (size_t i = 0; i < guild::BBS_ICONS.size(); ++i)
            add(static_cast<uint16_t>(BT_ICON + i), "", PanelButton::SECONDARY, PanelButton::ROUND);
        add(BT_SAVE_NOTICE, "Save");
        add(BT_SAVE_TITLES, "Save");
        add(BT_SAVE_EMBLEM, "Save");
        add(BT_GROW, "Add 5 Slots");
        add(BT_DISBAND, "Disband", PanelButton::TERTIARY);
        for (uint16_t i = 0; i < 8; ++i)
        {
            add(static_cast<uint16_t>(BT_EMBLEM + i), "", PanelButton::SECONDARY, PanelButton::ROUND);
            panel_button(buttons.at(BT_EMBLEM + i)).set_glyph(i % 2 ? UIIcons::Glyph::CHEVRON_RIGHT :
                UIIcons::Glyph::CHEVRON_LEFT);
        }
        for (auto& label : emblem_labels) label = Text(Text::A12M, Text::LEFT, Text::WHITE);
        for (size_t i = 0; i < titles.size(); ++i)
            titles[i] = PanelField(guild::TITLE_LIMIT, "Rank " + std::to_string(i + 1) + " title");

        name_field.input.set_enter_callback([this](std::string) { submit(); });
        reply_field.input.set_enter_callback([this](std::string) { reply(); });
        notice_field.input.set_enter_callback([this](std::string) { sent(guild::set_notice(notice_field.text())); });
        for (auto& field : titles) field.input.set_enter_callback([this](std::string) { save_titles(); });

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIGuild::load_art()
    {
        const auto emoticons = nl::nx::ui["GuildBBS.img"]["GuildBBS"]["Emoticon"];
        for (size_t i = 0; i < basic_icons.size(); ++i)
        {
            basic_icons[i] = Texture(emoticons["Basic"][std::to_string(i)]);
            panel_button(buttons.at(BT_ICON + i)).set_icon(basic_icons[i]);
        }
        for (size_t i = 0; i < cash_icons.size(); ++i) cash_icons[i] = Texture(emoticons["Cash"][std::to_string(i)]);
    }

    void UIGuild::update()
    {
        UIPanel::update();
        for (auto* field : shown_fields()) field->update(position);
        if (seen != game::SocialState::get().revision()) sync();
        if (board_seen != game::SocialState::get().board_revision()) sync_board();
        reload_emblem();
    }

    void UIGuild::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN && selected_tab() == MEMBERS && shows_field() &&
            !name_field.text().empty())
            submit();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    void UIGuild::send_scroll(double yoffset)
    {
        if (selected_tab() == BOARD)
        {
            board_scroll.scroll_wheel(yoffset);
            layout_board();
            return;
        }
        scroll.scroll_wheel(yoffset);
        arrange();
    }

    std::vector<PanelField*> UIGuild::shown_fields()
    {
        switch (selected_tab())
        {
        case BOARD:
            if (view == BoardView::THREAD) return {&reply_field};
            if (view == BoardView::COMPOSE) return {&post_title, &post_body};
            return {};
        case SETTINGS:
            if (section() == NOTICE) return {&notice_field};
            if (section() == TITLES) return {&titles[0], &titles[1], &titles[2], &titles[3], &titles[4]};
            return {};
        default:
            if (shows_field()) return {&name_field};
            return {};
        }
    }

    void UIGuild::release_focus()
    {
        for (auto* field : {&name_field, &post_title, &post_body, &reply_field, &notice_field, &titles[0], &titles[1],
                 &titles[2], &titles[3], &titles[4]})
            field->release();
    }

    void UIGuild::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release_focus();
    }

    void UIGuild::close()
    {
        release_focus();
        UIPanel::close();
    }

    const kitty_game_v1_GuildState& UIGuild::guild_state() const { return game::SocialState::get().guild().guild; }

    std::optional<size_t> UIGuild::find(int32_t id, bool invite) const
    {
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].id == id && entries[i].invite == invite) return i;
        return std::nullopt;
    }

    // Members in the server's order (rank, then id); outside a guild, the pending invitation. Tabs follow the rank.
    void UIGuild::sync()
    {
        const auto& owner = game::SocialState::get().guild();
        const auto& guild = owner.guild;
        seen = game::SocialState::get().revision();
        const auto kept = selected >= 0 ? std::optional<Row>(entries[selected]) : std::nullopt;
        const bool was_member = member;

        member = owner.has_guild;
        can_invite = member && guild::may_invite(guild);
        can_leave = member && guild::may_leave(guild);
        entries.clear();
        size_t online = 0;
        if (member)
        {
            for (pb_size_t i = 0; i < guild.members_count; ++i)
            {
                const auto& m = guild.members[i];
                const std::string detail = guild::rank_title(guild, m.rank) + " - Lv. " + std::to_string(m.level) +
                    " - " + (m.online ? "Channel " + std::to_string(m.channel_id) : "Offline");
                entries.push_back({m.character_id, str(m.name), detail, false, m.online, m.rank,
                    guild::may_set_rank(guild, m, m.rank - 1), guild::may_set_rank(guild, m, m.rank + 1),
                    guild::may_expel(guild, m)});
                online += m.online;
            }
        }
        else if (owner.has_invite)
        {
            const auto inviter = str(owner.invite.inviter_name);
            entries.push_back({owner.invite.guild_id, str(owner.invite.guild_name),
                "Invited by " + (inviter.empty() ? std::string("someone") : inviter), true, false, 0, false, false, false});
        }

        const auto found = kept ? find(kept->id, kept->invite) : std::nullopt;
        selected = found ? static_cast<int>(*found) : -1;
        capacity_text = member ? std::to_string(guild.members_count) + " / " + std::to_string(guild.capacity) : "";
        header_note.change_text(capacity_text);
        name_text = str(guild.name);
        notice_text = str(guild.notice);
        if (notice_text.empty()) notice_text = "No notice.";
        online_text = member ? std::to_string(online) + " online" : "";
        if (message.empty()) note.change_text(online_text);
        if (was_member != member) name_field.set_text("");
        name_field.hint.change_text(member ? "Character name" : "Guild name");

        const bool settings = member && guild::may_edit_notice(guild);
        if ((selected_tab() == BOARD && !member) || (selected_tab() == SETTINGS && !settings)) select_tab(MEMBERS);
        set_tab_visible(MEMBERS, member);
        set_tab_visible(BOARD, member);
        set_tab_visible(SETTINGS, settings);
        layout_content();
    }

    void UIGuild::tab_changed(size_t tab)
    {
        release_focus();
        picked = -1;
        if (tab == BOARD)
        {
            view = BoardView::LIST;
            board_scroll.reset();
            sent(guild::bbs_list(list_page));
        }
        if (tab == SETTINGS) prefill();
        layout_content();
    }

    void UIGuild::layout_content()
    {
        for (auto& [id, button] : buttons) button->set_active(false);
        const auto area = content();
        note_area = make_rect(area.l(), area.r(), area.b() - px(TARGET) - px(GAP) - px(NOTE), area.b() - px(TARGET) - px(GAP));
        switch (selected_tab())
        {
        case BOARD: return layout_board();
        case SETTINGS: return layout_settings();
        default: return layout_members();
        }
    }

    void UIGuild::draw_content(float) const
    {
        switch (selected_tab())
        {
        case BOARD: draw_board(); break;
        case SETTINGS: draw_settings(); break;
        default: draw_members(); break;
        }
        draw_text_in(header_note, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    UIElement::CursorResult UIGuild::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        for (auto* field : shown_fields())
            if (const auto state = field->cursor(down, cursorpos); state != Cursor::IDLE) return {state, true};
        switch (selected_tab())
        {
        case BOARD: return board_cursor(down, cursorpos);
        case SETTINGS: return settings_cursor(down, cursorpos);
        default: break;
        }
        if (scroll.cursor(cursorpos, down))
        {
            arrange();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        // Buttons on the selected card take the press before the card does.
        for (const uint16_t id : {BT_ACCEPT, BT_DECLINE, BT_PROMOTE, BT_DEMOTE, BT_EXPEL})
            if (buttons.at(id)->is_active() && buttons.at(id)->bounds(position).contains(cursorpos))
                return UIPanel::send_window_cursor(down, cursorpos);
        for (size_t slot = 0; slot < visible && first_row() + slot < entries.size(); ++slot)
        {
            if (!row_rect(slot).contains(cursorpos)) continue;
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && press != row_press)
            {
                row_press = press;
                select_row(static_cast<int>(first_row() + slot));
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIGuild::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down) || board_scroll.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIGuild::button_pressed(uint16_t id)
    {
        if (!active || !buttons.at(id)->is_active()) return Button::NORMAL;
        const Row* row = selected >= 0 && selected < static_cast<int>(entries.size()) ? &entries[selected] : nullptr;
        const Post* card = picked >= 0 && picked < static_cast<int>(board_posts.size()) ? &board_posts[picked] : nullptr;
        if (id >= BT_EMBLEM && id < BT_EMBLEM + 8)
        {
            const auto part = static_cast<guild::EmblemPart>((id - BT_EMBLEM) / 2);
            emblem_draft = guild::step_emblem(emblem_draft, part, (id - BT_EMBLEM) % 2 ? 1 : -1);
            layout_settings();
            return Button::NORMAL;
        }
        if (id >= BT_ICON && id < BT_ICON + guild::BBS_ICONS.size())
        {
            compose_icon = guild::BBS_ICONS[id - BT_ICON];
            layout_board();
            return Button::NORMAL;
        }
        switch (id)
        {
        case BT_CREATE:
        case BT_INVITE:
            submit();
            break;
        case BT_LEAVE:
            if (can_leave) sent(guild::leave());
            break;
        case BT_ACCEPT:
        case BT_DECLINE:
            if (row && row->invite) sent(guild::answer(row->id, id == BT_ACCEPT));
            break;
        case BT_PROMOTE:
            if (row && row->promote) sent(guild::set_rank(row->id, row->rank - 1));
            break;
        case BT_DEMOTE:
            if (row && row->demote) sent(guild::set_rank(row->id, row->rank + 1));
            break;
        case BT_EXPEL:
            if (row && row->expel) sent(guild::expel(row->id));
            break;
        case BT_NEW_POST:
            compose(false);
            break;
        case BT_EDIT_POST:
            compose(true);
            break;
        case BT_PREV:
        case BT_NEXT:
        {
            const int step = id == BT_NEXT ? 1 : -1;
            sent(view == BoardView::THREAD ? guild::bbs_read(opened_post.id, reply_page + step) :
                guild::bbs_list(list_page + step));
            break;
        }
        case BT_BACK:
            sent(guild::bbs_list(list_page));
            break;
        case BT_CANCEL_POST:
            view = editing >= 0 ? BoardView::THREAD : BoardView::LIST;
            release_focus();
            layout_content();
            break;
        case BT_SUBMIT_POST:
            post();
            break;
        case BT_POST_NOTICE:
            compose_notice = !compose_notice;
            layout_board();
            break;
        case BT_REPLY:
            reply();
            break;
        case BT_DELETE_REPLY:
            if (card && guild::may_moderate(guild_state(), card->author)) sent(guild::bbs_delete_reply(card->id, reply_page));
            break;
        case BT_DELETE_POST:
        {
            const int32_t thread = opened_post.id;
            UI::get().emplace<UIYesNo>("Delete the thread \"" + opened_post.title + "\"?",
                [thread](bool yes) { if (yes) confirmed(guild::bbs_delete(thread)); }, "Delete", "Keep", "Guild Board");
            break;
        }
        case BT_SAVE_NOTICE:
            sent(guild::set_notice(string_format::trim(notice_field.text())));
            break;
        case BT_SAVE_TITLES:
            save_titles();
            break;
        case BT_SAVE_EMBLEM:
            sent(guild::set_emblem(emblem_draft));
            break;
        case BT_GROW:
            if (guild::may_grow(guild_state())) sent(guild::increase_capacity());
            break;
        case BT_DISBAND:
            UI::get().emplace<UIYesNo>("Disband " + name_text + "? This deletes the guild and its board.",
                [](bool yes) { if (yes) confirmed(guild::disband()); }, "Disband", "Keep", "Disband Guild");
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIGuild::submit()
    {
        if (!shows_field()) return;
        const auto name = string_format::trim(name_field.text());
        if (name.empty()) return refuse(member ? "Enter a character name to invite." : "Enter a guild name.");
        sent(member ? guild::invite(name) : guild::create(name));
        name_field.set_text("");
    }

    void UIGuild::sent(uint64_t request)
    {
        if (!request) return refuse("The guild command could not be sent.");
        waiting = true;
        refused = false;
        message = "Sending...";
        note.change_text(message);
    }

    void UIGuild::refuse(std::string text)
    {
        waiting = false;
        refused = true;
        message = std::move(text);
        note.change_text(message);
    }

    void UIGuild::result(const std::string& text, bool refusal)
    {
        waiting = false;
        refused = refusal;
        message = text;
        note.change_text(message.empty() ? online_text : message);
    }
}
#endif
