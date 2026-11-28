#ifdef KITTY_TYPED_GAME
#include "UIGuild.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Guild.h"
#include "../../Net/SocialState.h"
#include "../../Util/Misc.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double CARD = 56;
        constexpr double CARD_GAP = 6;
        constexpr double PAD = 10;
        constexpr double LINE = 16;
        constexpr double BAR = 12;
        constexpr double NOTE = 20;
        constexpr double FIELD_WIDTH = 200;
        constexpr double FIELD_TEXT = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string str(const char* text) { return text ? text : ""; }

        PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }
    }

    UIGuild::UIGuild()
        : UIPanel("Guild"), guild_name(Text::A12B, Text::LEFT, Text::WHITE), notice(Text::A11M, Text::LEFT, Text::WHITE),
          create_hint(Text::A12M, Text::LEFT, Text::WHITE, "Guild name"),
          invite_hint(Text::A12M, Text::LEFT, Text::WHITE, "Character name"),
          empty_text(Text::A12M, Text::LEFT, Text::WHITE, "You are not in a guild."),
          note(Text::A12M, Text::LEFT, Text::WHITE), header_note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_CREATE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Create");
        buttons[BT_INVITE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Invite");
        buttons[BT_LEAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Leave", PanelButton::SECONDARY);
        buttons[BT_ACCEPT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Accept");
        buttons[BT_DECLINE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        buttons[BT_PROMOTE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Promote", PanelButton::SECONDARY);
        buttons[BT_DEMOTE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Demote", PanelButton::SECONDARY);
        buttons[BT_EXPEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Expel", PanelButton::TERTIARY);

        name_field = Textfield(Text::A12M, Text::LEFT, Text::SLATE, {}, 13);
        name_field.set_browser_input(Textfield::BrowserInput::Text);
        name_field.set_state(Textfield::NORMAL);
        name_field.set_enter_callback([this](std::string) { submit(); });

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIGuild::update()
    {
        UIPanel::update();
        name_field.update(position);
        if (seen != game::SocialState::get().revision()) sync();
    }

    void UIGuild::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN && shows_field() && !name_field.get_text().empty())
            submit();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    void UIGuild::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        arrange();
    }

    void UIGuild::release_focus()
    {
        if (name_field.get_state() == Textfield::FOCUSED) name_field.set_state(Textfield::NORMAL);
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

    std::optional<size_t> UIGuild::find(int32_t id, bool invite) const
    {
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].id == id && entries[i].invite == invite) return i;
        return std::nullopt;
    }

    // Members in the server's order (rank, then id); outside a guild, the pending invitation.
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
        if (message.empty()) note.change_text(member ? std::to_string(online) + " online" : "");
        if (was_member != member) name_field.change_text("");
        layout_content();
    }

    void UIGuild::build_views()
    {
        const auto card = row_rect(0);
        int actions = 0;
        for (const uint16_t id : {BT_PROMOTE, BT_DEMOTE, BT_EXPEL})
            actions += panel_button(buttons.at(id)).natural_width() + px(GAP);
        // Every card leaves room for the widest actions, so text does not change width with the selection.
        const int16_t width = static_cast<int16_t>(card.width() - 3 * px(PAD) - actions);
        views.clear();
        for (const auto& row : entries)
        {
            RowView view{Text(Text::A12B, Text::LEFT, Text::WHITE, row.name), Text(Text::A11M, Text::LEFT, Text::WHITE, row.detail)};
            fit_text(view.name, width);
            fit_text(view.detail, width);
            views.push_back(std::move(view));
        }
        const int16_t band_width = static_cast<int16_t>(band.width() - 2 * px(PAD));
        guild_name.change_text(name_text);
        notice.change_text(notice_text);
        fit_text(guild_name, band_width);
        fit_text(notice, band_width);
    }

    void UIGuild::select_row(int index)
    {
        selected = index >= 0 && index < static_cast<int>(entries.size()) ? index : -1;
        arrange();
    }

    void UIGuild::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };

        // Footer: the name field with Create or Invite at the left, Leave at the right.
        const int footer = area.b() - target;
        auto& create = panel_button(buttons.at(BT_CREATE));
        auto& invite = panel_button(buttons.at(BT_INVITE));
        const int widest = std::max(create.natural_width(), invite.natural_width());
        const int leave = panel_button(buttons.at(BT_LEAVE)).natural_width();
        const int field = std::max(0, std::min<int>(px(FIELD_WIDTH), area.width() - widest - leave - 2 * gap));
        field_box = make_rect(area.l(), area.l() + field, footer, area.b());
        for (auto* button : {&create, &invite})
            button->set_area(rel(make_rect(field_box.r() + gap, field_box.r() + gap + button->natural_width(), footer,
                area.b())));
        PanelButton::place_row({&panel_button(buttons.at(BT_LEAVE))}, rel(make_rect(area.l(), area.r(), footer, area.b())));
        const int text_top = field_box.t() + (field_box.height() - px(FIELD_TEXT)) / 2;
        name_field.set_bounds(rel(make_rect(field_box.l() + px(PAD), field_box.r() - px(PAD), text_top,
            text_top + px(FIELD_TEXT))));
        name_field.update(position);

        // A member sees the guild name and notice above the cards.
        note_area = make_rect(area.l(), area.r(), footer - gap - px(NOTE), footer - gap);
        band = member ? make_rect(area.l(), area.r(), area.t(), area.t() + 2 * px(LINE) + px(PAD)) : Rect();
        list = make_rect(area.l(), area.r(), member ? band.b() + gap : area.t(), note_area.t() - gap);
        visible = static_cast<size_t>(std::max(1, (list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(),
            list.t() + static_cast<int>(visible) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        scroll.set_extent(entries.size(), visible);
        build_views();
        arrange();
    }

    // Footer actions follow the viewer's state; card actions sit on the selected card while it is visible.
    void UIGuild::arrange()
    {
        buttons.at(BT_CREATE)->set_active(!member);
        buttons.at(BT_INVITE)->set_active(can_invite);
        buttons.at(BT_LEAVE)->set_active(can_leave);
        if (!shows_field()) release_focus();

        const int slot = selected - static_cast<int>(first_row());
        const auto card = selected >= 0 && slot >= 0 && slot < static_cast<int>(visible) ? row_rect(static_cast<size_t>(slot)) : Rect();
        const Row* row = card.empty() ? nullptr : &entries[selected];
        const std::pair<uint16_t, bool> actions[] = {{BT_ACCEPT, row && row->invite}, {BT_DECLINE, row && row->invite},
            {BT_PROMOTE, row && row->promote}, {BT_DEMOTE, row && row->demote}, {BT_EXPEL, row && row->expel}};
        std::vector<PanelButton*> shown;
        for (const auto& [id, active] : actions)
        {
            buttons.at(id)->set_active(active);
            if (active) shown.push_back(&panel_button(buttons.at(id)));
        }
        if (shown.empty()) return;
        const int inset = (px(CARD) - px(TARGET)) / 2;
        const auto area = make_rect(card.l() + px(PAD), card.r() - px(PAD), card.t() + inset, card.b() - inset);
        PanelButton::place_row(shown, Rect(area.getlt() - position, area.getrb() - position));
    }

    Rectangle<int16_t> UIGuild::row_rect(size_t slot) const
    {
        const int top = list.t() + static_cast<int>(slot) * (px(CARD) + px(CARD_GAP));
        return make_rect(list.l(), list.r() - px(BAR) - px(CARD_GAP), top, top + px(CARD));
    }

    void UIGuild::draw_content(float) const
    {
        const int line = px(LINE);
        if (member)
        {
            UIStyle::draw_rounded(band, UIStyle::CARD_RADIUS, UIStyle::CARD);
            const int y = band.t() + (band.height() - 2 * line) / 2;
            draw_text_in(guild_name, make_rect(band.l() + px(PAD), band.r() - px(PAD), y, y + line), Text::LEFT, UIStyle::TEXT);
            draw_text_in(notice, make_rect(band.l() + px(PAD), band.r() - px(PAD), y + line, y + 2 * line), Text::LEFT,
                UIStyle::TEXT_MUTED);
        }

        for (size_t slot = 0; slot < visible && first_row() + slot < entries.size(); ++slot)
        {
            const size_t index = first_row() + slot;
            const auto& row = entries[index];
            const auto card = row_rect(slot);
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);

            // Name over the rank, level and channel, or over the inviter; offline members are muted.
            const int y = card.t() + (card.height() - 2 * line) / 2;
            const auto text = make_rect(card.l() + px(PAD), card.r() - px(PAD), y, y + 2 * line);
            const Color name = row.invite || row.online ? UIStyle::TEXT : UIStyle::TEXT_MUTED;
            const Color detail = row.invite ? UIStyle::ORANGE : row.online ? UIStyle::PARTY : UIStyle::TEXT_MUTED;
            draw_text_in(views[index].name, make_rect(text.l(), text.r(), y, y + line), Text::LEFT, name);
            draw_text_in(views[index].detail, make_rect(text.l(), text.r(), y + line, y + 2 * line), Text::LEFT, detail);
            if (static_cast<int>(index) == selected)
                UIStyle::draw_outline(card, UIStyle::CARD_RADIUS, px(2), UIStyle::ORANGE);
        }
        scroll.draw();
        if (entries.empty()) draw_text_in(empty_text, list, Text::CENTER, UIStyle::TEXT_MUTED);

        draw_text_in(header_note, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);

        if (!shows_field()) return;
        UIStyle::draw_rounded(field_box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
        if (name_field.get_state() == Textfield::FOCUSED) UIStyle::draw_outline(field_box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
        name_field.draw(position);
        if (name_field.get_text().empty() && name_field.get_state() != Textfield::FOCUSED)
            draw_text_in(member ? invite_hint : create_hint, make_rect(field_box.l() + px(PAD), field_box.r(), field_box.t(),
                field_box.b()), Text::LEFT, UIStyle::TEXT_MUTED);
    }

    UIElement::CursorResult UIGuild::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            arrange();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        // The whole 44 px box focuses the field, whose own bounds are one text line.
        if (shows_field())
        {
            const auto text = name_field.get_bounds();
            const Point<int16_t> probe = field_box.contains(cursorpos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
            if (const auto state = name_field.send_cursor(probe, down); state != Cursor::IDLE) return {state, true};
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
        if (scroll.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIGuild::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        const Row* row = selected >= 0 ? &entries[selected] : nullptr;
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
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIGuild::submit()
    {
        if (!shows_field()) return;
        const auto name = string_format::trim(name_field.get_text());
        if (name.empty()) return refuse(member ? "Enter a character name to invite." : "Enter a guild name.");
        sent(member ? guild::invite(name) : guild::create(name));
        name_field.change_text("");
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
        note.change_text(message);
    }
}
#endif
