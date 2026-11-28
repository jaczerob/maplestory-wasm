#ifdef KITTY_TYPED_GAME
#include "UIGuild.h"
#include "UIGuildParts.h"

#include "../Components/TextFit.h"

#include <algorithm>

// The Guild panel's Members tab.
namespace jrc
{
    using namespace guild_ui;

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

    void UIGuild::layout_members()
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
        const auto field_box = make_rect(area.l(), area.l() + field, footer, area.b());
        for (auto* button : {&create, &invite})
            button->set_area(rel(make_rect(field_box.r() + gap, field_box.r() + gap + button->natural_width(), footer,
                area.b())));
        PanelButton::place_row({&panel_button(buttons.at(BT_LEAVE))}, rel(make_rect(area.l(), area.r(), footer, area.b())));
        name_field.place(field_box, position);

        // A member sees the guild name and notice above the cards.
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
        if (selected_tab() != MEMBERS) return;
        buttons.at(BT_CREATE)->set_active(!member);
        buttons.at(BT_INVITE)->set_active(can_invite);
        buttons.at(BT_LEAVE)->set_active(can_leave);
        if (!shows_field()) name_field.release();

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

    void UIGuild::draw_members() const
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
        if (shows_field()) name_field.draw(position);
    }
}
#endif
