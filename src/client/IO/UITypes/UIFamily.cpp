#ifdef KITTY_TYPED_GAME
#include "UIFamily.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../../Constants.h"
#include "../../Net/SocialState.h"
#include "../../Net/TypedField.h"
#include "../../Util/Misc.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;
        using family::Relation;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44, GAP = 8, CARD = 48, CARD_GAP = 6, PAD = 10, LINE = 16, BAR = 12, NOTE = 20,
            PLATE = 44, INDENT = 14, CROWN = 14;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string str(const char* text) { return text ? text : ""; }

        std::string plural(int32_t value, const std::string& noun)
        {
            return std::to_string(value) + " " + noun + (value == 1 ? "" : "s");
        }

        PanelButton& panel_button(const std::unique_ptr<Button>& button) { return static_cast<PanelButton&>(*button); }

        // A command sent from a dialog, noted in the Family panel if it is still there.
        void confirmed(uint64_t request)
        {
            if (auto window = UI::get().get_element<UIFamily>()) window->sent(request);
        }

        // Generation in the chart: the leader above the seniors, the owner's juniors below.
        int generation(Relation relation)
        {
            switch (relation)
            {
            case Relation::LEADER: return 0;
            case Relation::GRAND_SENIOR: return 1;
            case Relation::SENIOR: return 2;
            case Relation::JUNIOR: return 4;
            case Relation::GRAND_JUNIOR: return 5;
            default: return 3;
            }
        }

        std::string relation_text(const kitty_game_v1_FamilyState& family, const kitty_game_v1_FamilyMember& member,
            Relation relation)
        {
            switch (relation)
            {
            case Relation::OWNER: return "You";
            case Relation::LEADER: return "Leader";
            case Relation::GRAND_SENIOR: return "Senior's senior";
            case Relation::SENIOR: return "Senior";
            case Relation::CO_JUNIOR: return "Co-junior";
            case Relation::JUNIOR: return "Junior";
            case Relation::GRAND_JUNIOR:
            {
                const auto* senior = family::find(family, member.senior_id);
                return "Junior of " + (senior ? str(senior->name) : std::string("your junior"));
            }
            default: return "Member";
            }
        }
    }

    UIFamily::UIFamily()
        : UIPanel("Family"), band_lines{Text(Text::A12B, Text::LEFT, Text::WHITE), Text(Text::A11M, Text::LEFT, Text::WHITE),
              Text(Text::A11M, Text::LEFT, Text::WHITE)}, invite_text(Text::A12M, Text::LEFT, Text::WHITE),
          empty_text(Text::A12M, Text::CENTER, Text::WHITE, "You are not in a family."),
          note(Text::A12M, Text::LEFT, Text::WHITE), header_note(Text::A12M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_FOUND] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Found");
        buttons[BT_INVITE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Add Junior");
        buttons[BT_PRECEPTS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Precepts", PanelButton::SECONDARY);
        buttons[BT_LEAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Leave", PanelButton::SECONDARY);
        buttons[BT_ACCEPT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Accept");
        buttons[BT_DECLINE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIFamily::update()
    {
        UIPanel::update();
        if (seen != game::SocialState::get().revision()) sync();
    }

    void UIFamily::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
    }

    // The pedigree in the server's chart order; texts and actions follow the owner's place in it.
    void UIFamily::sync()
    {
        const auto& state = game::SocialState::get().family();
        const auto& family = state.family;
        const int32_t owner = game::TypedField::get().owner();
        seen = game::SocialState::get().revision();
        member = state.has_family;
        can_invite = family::may_invite(state, owner);
        can_leave = family::may_leave(state, owner);
        can_set = family::may_set_precepts(state, owner);
        invite_senior = state.has_invite ? state.invite.senior_id : 0;
        const auto senior = str(state.invite.senior_name);
        invite_line = (senior.empty() ? "Someone" : senior) + " invited you to be their junior.";

        entries.clear();
        int top = generation(Relation::GRAND_JUNIOR);
        for (pb_size_t i = 0; member && i < family.members_count; ++i)
        {
            const auto& m = family.members[i];
            const auto relation = family::relation(family, m, owner);
            const std::string detail = relation_text(family, m, relation) + " - Lv. " + std::to_string(m.level) +
                " - Rep " + std::to_string(m.reputation) + " / " + std::to_string(m.total_reputation) + " - " +
                (m.online ? "Channel " + std::to_string(m.channel_id) : "Offline");
            entries.push_back({m.character_id, str(m.name), detail, generation(relation),
                m.character_id == family.leader_id, relation == Relation::OWNER, m.online});
            top = std::min(top, entries.back().depth);
        }
        for (auto& row : entries) row.depth -= top;

        const auto* self = member ? family::find(family, owner) : nullptr;
        const auto precepts = str(family.precepts);
        band_texts = {member ? str(family.name) + " Family" : "", self ? "Reputation " + std::to_string(self->reputation) +
            " / " + std::to_string(self->total_reputation) + " - " + std::to_string(self->today_reputation) + " today" : "",
            !member ? "" : precepts.empty() ? "No precepts yet." : "Precepts: " + precepts};
        header_note.change_text(member ? plural(family.total_members, "member") + " - " +
            plural(family.total_generations, "generation") : "");
        layout_content();
    }

    void UIFamily::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP), pad = px(PAD);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };

        // Footer actions at the right; the status line above them.
        const int footer = area.b() - target;
        std::vector<PanelButton*> footer_row;
        const std::pair<uint16_t, bool> actions[] = {{BT_LEAVE, can_leave}, {BT_PRECEPTS, can_set},
            {BT_INVITE, can_invite}, {BT_FOUND, !member}};
        for (const auto& [id, shown] : actions)
        {
            buttons.at(id)->set_active(shown);
            if (shown) footer_row.push_back(&panel_button(buttons.at(id)));
        }
        PanelButton::place_row(footer_row, rel(make_rect(area.l(), area.r(), footer, area.b())));
        note_area = make_rect(area.l(), area.r(), footer - gap - px(NOTE), footer - gap);

        // The family band, then the pending invitation, then the chart.
        band = member ? make_rect(area.l(), area.r(), area.t(), area.t() + 3 * px(LINE) + pad) : Rect();
        const int below_band = member ? band.b() + gap : area.t();
        invite_card = invite_senior ? make_rect(area.l(), area.r(), below_band, below_band + px(PLATE) + 2 * pad) : Rect();
        buttons.at(BT_ACCEPT)->set_active(invite_senior != 0);
        buttons.at(BT_DECLINE)->set_active(invite_senior != 0);
        if (invite_senior)
        {
            const int inset = (invite_card.height() - target) / 2;
            const int left = PanelButton::place_row({&panel_button(buttons.at(BT_DECLINE)),
                &panel_button(buttons.at(BT_ACCEPT))}, rel(make_rect(invite_card.l() + pad, invite_card.r() - pad,
                invite_card.t() + inset, invite_card.b() - inset)));
            invite_text.change_text(invite_line);
            fit_text(invite_text, static_cast<int16_t>(std::max(0, left + position.x() - invite_card.l() - 2 * pad)));
        }
        list = make_rect(area.l(), area.r(), invite_senior ? invite_card.b() + gap : below_band, note_area.t() - gap);
        visible = static_cast<size_t>(std::max(1, (list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(),
            list.t() + static_cast<int>(visible) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        scroll.set_extent(entries.size(), visible);
        arrange();
    }

    // Fits each card's texts to its indented width and the band's to the band.
    void UIFamily::arrange()
    {
        views.clear();
        for (const auto& row : entries)
        {
            const int width = list.width() - px(BAR) - px(CARD_GAP) - row.depth * px(INDENT) - 2 * px(PAD);
            RowView view{Text(Text::A12B, Text::LEFT, Text::WHITE, row.name), Text(Text::A11M, Text::LEFT, Text::WHITE,
                row.detail)};
            fit_text(view.name, static_cast<int16_t>(std::max(0, width - (row.leader ? px(CROWN) + px(PAD) / 2 : 0))));
            fit_text(view.detail, static_cast<int16_t>(std::max(0, width)));
            views.push_back(std::move(view));
        }
        const auto width = static_cast<int16_t>(std::max(0, band.width() - 2 * px(PAD)));
        for (size_t i = 0; i < band_lines.size(); ++i)
        {
            band_lines[i].change_text(band_texts[i]);
            fit_text(band_lines[i], width);
        }
    }

    Rectangle<int16_t> UIFamily::row_rect(size_t slot) const
    {
        const int top = list.t() + static_cast<int>(slot) * (px(CARD) + px(CARD_GAP));
        const size_t index = first_row() + slot;
        const int indent = index < entries.size() ? entries[index].depth * px(INDENT) : 0;
        return make_rect(list.l() + indent, list.r() - px(BAR) - px(CARD_GAP), top, top + px(CARD));
    }

    void UIFamily::draw_content(float) const
    {
        const int line = px(LINE), pad = px(PAD);
        if (member)
        {
            UIStyle::draw_rounded(band, UIStyle::CARD_RADIUS, UIStyle::CARD);
            const int y = band.t() + (band.height() - 3 * line) / 2;
            for (int i = 0; i < 3; ++i)
                draw_text_in(band_lines[i], make_rect(band.l() + pad, band.r() - pad, y + i * line, y + (i + 1) * line),
                    Text::LEFT, i == 0 ? UIStyle::TEXT : i == 1 ? UIStyle::ORANGE : UIStyle::TEXT_MUTED);
        }
        if (invite_senior)
        {
            UIStyle::draw_rounded(invite_card, UIStyle::CARD_RADIUS, UIStyle::CARD);
            draw_text_in(invite_text, make_rect(invite_card.l() + pad, invite_card.r(), invite_card.t(), invite_card.b()),
                Text::LEFT, UIStyle::TEXT);
        }

        for (size_t slot = 0; slot < visible && first_row() + slot < entries.size(); ++slot)
        {
            const size_t index = first_row() + slot;
            const auto& row = entries[index];
            const auto card = row_rect(slot);
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);

            // Name and the leader's crown over the relation, level, reputation and presence; offline is muted.
            const int y = card.t() + (card.height() - 2 * line) / 2;
            const auto text = make_rect(card.l() + pad, card.r() - pad, y, y + line);
            draw_text_in(views[index].name, text, Text::LEFT, row.online ? UIStyle::TEXT : UIStyle::TEXT_MUTED);
            if (row.leader)
            {
                const int left = text.l() + views[index].name.width() + pad / 2, size = px(CROWN);
                UIIcons::draw_glyph_in(UIIcons::Glyph::CROWN, make_rect(left, left + size, y + (line - size) / 2,
                    y + (line + size) / 2), UIStyle::ORANGE);
            }
            draw_text_in(views[index].detail, make_rect(text.l(), text.r(), y + line, y + 2 * line), Text::LEFT,
                row.online ? UIStyle::PARTY : UIStyle::TEXT_MUTED);
            if (row.owner) UIStyle::draw_outline(card, UIStyle::CARD_RADIUS, px(2), UIStyle::STEEL);
        }
        scroll.draw();
        if (entries.empty()) draw_text_in(empty_text, list, Text::CENTER, UIStyle::TEXT_MUTED);
        draw_text_in(header_note, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    UIElement::CursorResult UIFamily::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIFamily::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIFamily::button_pressed(uint16_t id)
    {
        if (!active || !buttons.at(id)->is_active()) return Button::NORMAL;
        switch (id)
        {
        case BT_FOUND:
            sent(family::create());
            break;
        case BT_INVITE:
            ask_name();
            break;
        case BT_PRECEPTS:
            ask_precepts();
            break;
        case BT_LEAVE:
            confirm_leave();
            break;
        case BT_ACCEPT:
        case BT_DECLINE:
            sent(family::answer(invite_senior, id == BT_ACCEPT));
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIFamily::ask_name()
    {
        UI::get().emplace<UIEnterText>("Add Junior", "Name a character on this map to invite as your junior.",
            [](const std::string& name) {
                const auto trimmed = string_format::trim(name);
                if (trimmed.empty()) return;
                confirmed(family::invite(trimmed));
            }, family::NAME_LIMIT, "Invite");
    }

    void UIFamily::ask_precepts()
    {
        UI::get().emplace<UIEnterText>("Family Precepts", "Write the precepts every member of your family reads.",
            [](const std::string& text) { confirmed(family::set_precepts(string_format::trim(text))); },
            family::PRECEPTS_LIMIT, "Save");
    }

    void UIFamily::confirm_leave()
    {
        const auto& family = game::SocialState::get().family().family;
        const auto* self = family::find(family, game::TypedField::get().owner());
        const auto* senior = self ? family::find(family, self->senior_id) : nullptr;
        const auto name = senior ? str(senior->name) : std::string("your senior");
        UI::get().emplace<UIYesNo>("Leave " + name + "? Your juniors leave with you and start a new family.",
            [](bool yes) { if (yes) confirmed(family::leave()); }, "Leave", "Stay", "Leave Family");
    }

    void UIFamily::sent(uint64_t request)
    {
        if (!request) return refuse("The family command could not be sent.");
        waiting = true;
        refused = false;
        note.change_text("Sending...");
    }

    void UIFamily::refuse(const std::string& text)
    {
        waiting = false;
        refused = true;
        note.change_text(text);
    }

    void UIFamily::result(const std::string& text, bool refusal)
    {
        waiting = false;
        refused = refusal;
        note.change_text(text);
    }
}
#endif
