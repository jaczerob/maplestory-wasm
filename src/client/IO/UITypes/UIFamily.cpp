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
#include <ctime>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;
        using family::Relation;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44, GAP = 8, CARD = 48, CARD_GAP = 6, PAD = 10, LINE = 16, BAR = 12, NOTE = 20,
            INDENT = 14, CROWN = 14, PERK_ROW = 68;
        // Band lines by index: family name, reputation, precepts, spouse, active rates.
        constexpr size_t NAME_LINE = 0, REPUTATION_LINE = 1, SPOUSE_LINE = 3, RATES_LINE = 4;
        const Color BAND_COLORS[] = {UIStyle::TEXT, UIStyle::ORANGE, UIStyle::TEXT_MUTED, UIStyle::STEEL, UIStyle::PARTY};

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

        // Local "HH:MM" of a Unix millisecond time.
        std::string clock_text(int64_t ms)
        {
            const auto seconds = static_cast<std::time_t>(ms / 1000);
            const std::tm* local = std::localtime(&seconds);
            char text[8] = {};
            if (!local || !std::strftime(text, sizeof(text), "%H:%M", local)) return "later";
            return text;
        }

        // A screen rectangle relative to the window at origin.
        Rect relative_to(const Rect& screen, Point<int16_t> origin)
        {
            return {screen.getlt() - origin, screen.getrb() - origin};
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

        // The partner's presence, named when the pedigree lists them; empty while unmarried.
        std::string spouse_text(const kitty_game_v1_OwnerFamily& state, const kitty_game_v1_OwnerMarriage& marriage)
        {
            if (marriage.partner_id <= 0) return "";
            const auto* partner = state.has_family ? family::find(state.family, marriage.partner_id) : nullptr;
            return (partner ? "Spouse " + str(partner->name) : std::string("Spouse")) + " - " +
                (marriage.online ? "Channel " + std::to_string(marriage.channel_id) : "Offline");
        }
    }

    UIFamily::UIFamily()
        : UIPanel("Family", {"Chart", "Entitlements"}), band_lines{Text(Text::A12B, Text::LEFT, Text::WHITE),
              Text(Text::A11M, Text::LEFT, Text::WHITE), Text(Text::A11M, Text::LEFT, Text::WHITE),
              Text(Text::A11M, Text::LEFT, Text::WHITE), Text(Text::A11M, Text::LEFT, Text::WHITE)},
          empty_text(Text::A12M, Text::CENTER, Text::WHITE, "You are not in a family."),
          note(Text::A12M, Text::LEFT, Text::WHITE), header_note(Text::A12M, Text::LEFT, Text::WHITE),
          invite{{}, Text(Text::A12M, Text::LEFT, Text::WHITE)}, summon{{}, Text(Text::A12M, Text::LEFT, Text::WHITE)}
    {
        buttons[BT_FOUND] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Found");
        buttons[BT_INVITE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Add Junior");
        buttons[BT_PRECEPTS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Precepts", PanelButton::SECONDARY);
        buttons[BT_LEAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Leave", PanelButton::SECONDARY);
        buttons[BT_ACCEPT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Accept");
        buttons[BT_DECLINE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        buttons[BT_GO] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Go");
        buttons[BT_STAY] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Decline", PanelButton::SECONDARY);
        buttons[BT_USE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Use");
        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIFamily::update()
    {
        UIPanel::update();
        if (seen != game::SocialState::get().revision() || (next_expiry && family::now_ms() >= next_expiry)) sync();
    }

    void UIFamily::send_scroll(double yoffset)
    {
        if (selected_tab() == ENTITLEMENTS) perks.scroll_wheel(yoffset);
        else scroll.scroll_wheel(yoffset);
    }

    // The pedigree in the server's chart order; texts and actions follow the owner's place in it.
    void UIFamily::sync()
    {
        const auto& social = game::SocialState::get();
        const auto& state = social.family();
        const auto& family = state.family;
        const int32_t owner = game::TypedField::get().owner();
        seen = social.revision();
        member = state.has_family;
        can_invite = family::may_invite(state, owner);
        can_leave = family::may_leave(state, owner);
        can_set = family::may_set_precepts(state, owner);
        invite_senior = state.has_invite ? state.invite.senior_id : 0;
        const auto senior = str(state.invite.senior_name);
        invite_line = (senior.empty() ? "Someone" : senior) + " invited you to be their junior.";
        summon_inviter = state.has_summon ? state.summon.inviter_id : 0;
        summon_line = family::summon_text(state.summon);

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
        band_texts[NAME_LINE] = member ? str(family.name) + " Family" : "";
        band_texts[REPUTATION_LINE] = self ? "Reputation " + std::to_string(self->reputation) + " / " +
            std::to_string(self->total_reputation) + " - " + std::to_string(self->today_reputation) + " today" : "";
        band_texts[2] = !member ? "" : precepts.empty() ? "No precepts yet." : "Precepts: " + precepts;
        band_texts[SPOUSE_LINE] = spouse_text(state, social.marriage());
        header_note.change_text(member ? plural(family.total_members, "member") + " - " +
            plural(family.total_generations, "generation") : "");

        // Outside a family only the chart shows, without the tab strip.
        if (!member) select_tab(CHART);
        set_tab_visible(CHART, member);
        set_tab_visible(ENTITLEMENTS, member);
        sync_entitlements();
        layout_content();
    }

    // Each entitlement's cost and today's state from the owner's reputation; the unexpired rates.
    void UIFamily::sync_entitlements()
    {
        const auto& state = game::SocialState::get().family();
        const auto* self = member ? family::find(state.family, game::TypedField::get().owner()) : nullptr;
        std::vector<PanelList::Row> rows;
        for (int32_t id = 0; id < static_cast<int32_t>(family::ENTITLEMENTS.size()); ++id)
        {
            const auto& entitlement = family::ENTITLEMENTS[id];
            const int32_t short_by = entitlement.cost - (self ? self->reputation : 0);
            PanelList::Row row;
            row.name = entitlement.name;
            row.detail = std::to_string(entitlement.cost) + " rep";
            row.note = family::used_today(state.family, id) ? "Used today" :
                short_by > 0 ? "Needs " + std::to_string(short_by) + " more" : "Once a day";
            row.description = entitlement.description;
            rows.push_back(std::move(row));
        }
        perks.set_rows(rows);

        std::string text;
        next_expiry = 0;
        for (const auto& rate : family::active_rates(state, family::now_ms()))
        {
            text += (text.empty() ? "Active: " : ", ") + rate.label + " until " + clock_text(rate.expires_ms);
            next_expiry = next_expiry ? std::min(next_expiry, rate.expires_ms) : rate.expires_ms;
        }
        band_texts[RATES_LINE] = text.empty() ? "No active rates." : text;
    }

    void UIFamily::tab_changed(size_t)
    {
        layout_content();
    }

    // Band lines shown on the current tab: the chart's nonempty lines, or the reputation over the rates.
    std::vector<size_t> UIFamily::band_rows() const
    {
        if (selected_tab() == ENTITLEMENTS) return {REPUTATION_LINE, RATES_LINE};
        std::vector<size_t> shown;
        for (size_t i = 0; i < RATES_LINE; ++i)
            if (!band_texts[i].empty()) shown.push_back(i);
        return shown;
    }

    void UIFamily::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP), pad = px(PAD);
        const bool chart = selected_tab() == CHART;

        // Footer actions at the right; the status line above them.
        const int footer = area.b() - target;
        std::vector<PanelButton*> footer_row;
        const std::pair<uint16_t, bool> actions[] = {{BT_USE, !chart}, {BT_LEAVE, chart && can_leave},
            {BT_PRECEPTS, chart && can_set}, {BT_INVITE, chart && can_invite}, {BT_FOUND, chart && !member}};
        for (const auto& [id, shown] : actions)
        {
            buttons.at(id)->set_active(shown);
            if (shown) footer_row.push_back(&panel_button(buttons.at(id)));
        }
        PanelButton::place_row(footer_row, relative_to(make_rect(area.l(), area.r(), footer, area.b()), position));
        note_area = make_rect(area.l(), area.r(), footer - gap - px(NOTE), footer - gap);
        panel_button(buttons.at(BT_USE)).set_enabled(family::may_use(game::SocialState::get().family(),
            game::TypedField::get().owner(), perks.selected()));

        // The band, then the pending invitation and summon on the chart, then the chart or the entitlements. While
        // one row would not fit, the band and then the invitation card give way.
        int lines = static_cast<int>(band_rows().size());
        bool asks_invite = chart && invite_senior, asks_summon = chart && summon_inviter;
        const int prompt = target + pad, row = px(chart ? CARD : PERK_ROW), bottom = note_area.t() - gap;
        const auto list_top = [&] {
            return area.t() + (lines ? lines * px(LINE) + pad + gap : 0) + (asks_invite + asks_summon) * (prompt + gap);
        };
        while (bottom - list_top() < row && (lines || asks_invite))
        {
            if (lines) lines = 0;
            else asks_invite = false;
        }
        band = lines ? make_rect(area.l(), area.r(), area.t(), area.t() + lines * px(LINE) + pad) : Rect();
        int top = lines ? band.b() + gap : area.t();
        top = place_prompt(invite, asks_invite ? invite_line : "", BT_ACCEPT, BT_DECLINE, top);
        top = place_prompt(summon, asks_summon ? summon_line : "", BT_GO, BT_STAY, top);
        list = make_rect(area.l(), area.r(), top, bottom);
        perks.set_area(list, px(PERK_ROW), false);
        visible = static_cast<size_t>(std::max(1, (list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(),
            list.t() + static_cast<int>(visible) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        scroll.set_extent(entries.size(), visible);
        arrange();
    }

    int UIFamily::place_prompt(Prompt& prompt, const std::string& line, uint16_t yes, uint16_t no, int top)
    {
        const bool shown = !line.empty();
        buttons.at(yes)->set_active(shown);
        buttons.at(no)->set_active(shown);
        const auto area = content();
        const int pad = px(PAD);
        prompt.card = shown ? make_rect(area.l(), area.r(), top, top + px(TARGET) + pad) : Rect();
        if (!shown) return top;
        const int inset = (prompt.card.height() - px(TARGET)) / 2;
        const int left = PanelButton::place_row({&panel_button(buttons.at(no)), &panel_button(buttons.at(yes))},
            relative_to(make_rect(prompt.card.l() + pad, prompt.card.r() - pad, prompt.card.t() + inset,
            prompt.card.b() - inset), position));
        prompt.text.change_text(line);
        fit_text(prompt.text, static_cast<int16_t>(std::max(0, left + position.x() - prompt.card.l() - 2 * pad)));
        return prompt.card.b() + px(GAP);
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
        const auto shown = band_rows();
        if (!band.empty())
        {
            UIStyle::draw_rounded(band, UIStyle::CARD_RADIUS, UIStyle::CARD);
            const int y = band.t() + (band.height() - static_cast<int>(shown.size()) * line) / 2;
            for (size_t i = 0; i < shown.size(); ++i)
            {
                const int t = y + static_cast<int>(i) * line;
                draw_text_in(band_lines[shown[i]], make_rect(band.l() + pad, band.r() - pad, t, t + line), Text::LEFT,
                    BAND_COLORS[shown[i]]);
            }
        }
        for (const auto* prompt : {&invite, &summon})
        {
            if (prompt->card.empty()) continue;
            UIStyle::draw_rounded(prompt->card, UIStyle::CARD_RADIUS, UIStyle::CARD);
            draw_text_in(prompt->text, make_rect(prompt->card.l() + pad, prompt->card.r(), prompt->card.t(),
                prompt->card.b()), Text::LEFT, UIStyle::TEXT);
        }

        if (selected_tab() == ENTITLEMENTS) perks.draw();
        else
        {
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
        }
        draw_text_in(header_note, header_actions(), Text::RIGHT, UIStyle::NAV_TEXT);
        draw_text_in(note, note_area, Text::LEFT, refused ? UIStyle::HP : waiting ? UIStyle::TEXT_MUTED : UIStyle::TEXT);
    }

    UIElement::CursorResult UIFamily::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        const CursorResult claimed{down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (selected_tab() == CHART)
        {
            if (scroll.cursor(cursorpos, down)) return claimed;
            return UIPanel::send_window_cursor(down, cursorpos);
        }
        if (perks.cursor(cursorpos, down)) return claimed;
        if (const int row = perks.row_at(cursorpos); row >= 0)
        {
            if (down && row != perks.selected())
            {
                perks.select(row);
                layout_content();
            }
            return claimed;
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIFamily::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (selected_tab() == CHART ? scroll.cursor(cursorpos, down) : perks.cursor(cursorpos, down)) return down;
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
        case BT_GO:
        case BT_STAY:
            sent(family::answer_summon(summon_inviter, id == BT_GO));
            break;
        case BT_USE:
            if (const int32_t pick = perks.selected();
                family::may_use(game::SocialState::get().family(), game::TypedField::get().owner(), pick))
                family::targeted(pick) ? ask_target(pick) : confirm_use(pick);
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

    // Reunion and summon name a family member on this channel.
    void UIFamily::ask_target(int32_t id)
    {
        const bool reunion = id == family::REUNION;
        UI::get().emplace<UIEnterText>(family::ENTITLEMENTS[id].name, reunion ?
            "Name a family member on this channel to teleport to." :
            "Name a family member on this channel to summon to your map.",
            [id](const std::string& name) {
                const auto trimmed = string_format::trim(name);
                if (trimmed.empty()) return;
                confirmed(family::use(id, trimmed));
            }, family::NAME_LIMIT, reunion ? "Teleport" : "Summon");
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

    void UIFamily::confirm_use(int32_t id)
    {
        const auto& entitlement = family::ENTITLEMENTS[id];
        UI::get().emplace<UIYesNo>("Spend " + std::to_string(entitlement.cost) + " reputation on " + entitlement.name +
            "?", [id](bool yes) { if (yes) confirmed(family::use(id)); }, "Use", "Cancel", entitlement.name);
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
