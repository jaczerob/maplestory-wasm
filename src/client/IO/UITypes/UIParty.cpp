#include "UIParty.h"

#include "UINotice.h"
#include "UIStatusBar.h"
#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Character/Job.h"
#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/GameplayPackets.h"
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
        constexpr double CARD = 68;
        constexpr double CARD_GAP = 6;
        constexpr double PAD = 10;
        constexpr double LINE = 16;
        constexpr double BAR = 12;
        constexpr double HP_WIDTH = 140;
        constexpr double HP_HEIGHT = 8;
        constexpr double CROWN = 14;
        constexpr double FIELD_WIDTH = 220;
        constexpr double FIELD_TEXT = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::string trim(const std::string& value)
        {
            const size_t first = value.find_first_not_of(' ');
            if (first == std::string::npos) return "";
            return value.substr(first, value.find_last_not_of(' ') - first + 1);
        }

        void send_status_line(const std::string& message)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline(message, UIChatbar::YELLOW);
        }

        void answer_invite(bool accept, int32_t party_id, const std::string& inviter)
        {
            if (accept)
            {
                JoinPartyPacket(party_id).dispatch();
                send_status_line("[Party] Sent invitation accept request.");
            }
            else
            {
                DenyPartyInvitePacket(inviter).dispatch();
                send_status_line("[Party] Declined invitation from " + inviter + ".");
            }
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->clear_pending_party_invite();
        }
    }

    UIParty::UIParty()
        : UIPanel("Party"), empty_text(Text::A12M, Text::LEFT, Text::WHITE, "Not in a party."),
          invite_hint(Text::A12M, Text::LEFT, Text::WHITE, "Character name")
    {
        buttons[BT_CREATE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Create", PanelButton::SECONDARY);
        buttons[BT_LEAVE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Leave", PanelButton::SECONDARY);
        buttons[BT_INVITE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Invite");
        buttons[BT_KICK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Kick", PanelButton::TERTIARY);
        buttons[BT_LEAD] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Make Leader", PanelButton::SECONDARY);

        // Typed invite names stay in the field; the name is sent on Enter or Invite.
        invite_field = Textfield(Text::A12M, Text::LEFT, Text::SLATE, {}, 13);
        invite_field.set_browser_input(Textfield::BrowserInput::Text);
        invite_field.set_state(Textfield::NORMAL);
        invite_field.set_enter_callback([this](std::string) { send_invite(); });

        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            set_party_state(statusbar->get_party_id(), statusbar->get_party_leader_id(), statusbar->get_party_members());

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIParty::show_invite(int32_t invite_party_id, const std::string& inviter)
    {
        UI::get().emplace<UIYesNo>(inviter + " invited you to a party.", [invite_party_id, inviter](bool yes) {
            answer_invite(yes, invite_party_id, inviter);
        }, "Accept", "Decline", "Party Invite");
    }

    void UIParty::update()
    {
        UIPanel::update();
        invite_field.update(position);
        if (!maps_stale) return;
        // Map names read NX data, so they load here rather than in the packet handlers.
        maps_stale = false;
        map_names.clear();
        for (const auto& member : party_members)
            map_names.push_back(member.map_id > 0 ? NxHelper::Map::get_map_info_by_id(member.map_id).full_name : "");
        build_views();
    }

    void UIParty::send_key(int32_t keycode, bool pressed, bool escape)
    {
        if (pressed && !escape && keycode == KeyAction::RETURN && !invite_field.get_text().empty())
            send_invite();
        else
            UIPanel::send_key(keycode, pressed, escape);
    }

    void UIParty::send_scroll(double yoffset)
    {
        scroll.scroll_wheel(yoffset);
        arrange();
    }

    void UIParty::release_focus()
    {
        if (invite_field.get_state() == Textfield::FOCUSED)
            invite_field.set_state(Textfield::NORMAL);
    }

    void UIParty::toggle_active()
    {
        const bool was_active = active;
        UIPanel::toggle_active();
        if (was_active && !active) release_focus();
    }

    void UIParty::close()
    {
        release_focus();
        UIPanel::close();
    }

    void UIParty::set_party_state(int32_t in_party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members)
    {
        party_id = in_party_id;
        party_leader_id = leader_id;
        party_members = members;
        maps_stale = true;
        sync();
    }

    void UIParty::clear_party_state()
    {
        party_id = -1;
        party_leader_id = -1;
        party_members.clear();
        sync();
    }

    void UIParty::set_party_leader(int32_t leader_id)
    {
        party_leader_id = leader_id;
        sync();
    }

    void UIParty::update_party_member_hp(int32_t cid, int32_t hp, int32_t max_hp)
    {
        for (UIChatbar::PartyMember& member : party_members)
        {
            if (member.id == cid)
            {
                member.hp = hp;
                member.max_hp = max_hp;
                sync();
                return;
            }
        }
    }

    bool UIParty::is_leader() const
    {
        return party_id > 0 && Stage::get().is_player(party_leader_id);
    }

    void UIParty::select_member(int index)
    {
        selected = index >= 0 && index < static_cast<int>(party_members.size()) ? index : -1;
        build_views();
        arrange();
    }

    bool UIParty::shows_actions() const
    {
        return is_leader() && selected >= 0 && selected < static_cast<int>(party_members.size()) &&
            !Stage::get().is_player(party_members[selected].id);
    }

    void UIParty::sync()
    {
        if (selected >= static_cast<int>(party_members.size())) selected = -1;
        build_views();
        scroll.set_extent(party_members.size(), visible);
        arrange();
    }

    void UIParty::build_views()
    {
        const auto card = row_rect(0);
        views.clear();
        for (size_t i = 0; i < party_members.size(); ++i)
        {
            const auto& member = party_members[i];
            const bool leader = member.id == party_leader_id;
            const int16_t width = text_rect(card).width();
            MemberView view{Text(Text::A12B, Text::LEFT, Text::WHITE, member.name),
                Text(Text::A11B, Text::LEFT, Text::WHITE, "Lv. " + std::to_string(member.level)),
                Text(Text::A11M, Text::LEFT, Text::WHITE, Job(static_cast<uint16_t>(member.job_id)).get_name()),
                Text(Text::A11M, Text::LEFT, Text::WHITE, i < map_names.size() ? map_names[i] : ""),
                Text(Text::A11B, Text::LEFT, Text::WHITE,
                    member.max_hp > 0 ? std::to_string(member.hp) + " / " + std::to_string(member.max_hp) : ""),
                member.max_hp > 0 ? std::clamp(static_cast<float>(member.hp) / member.max_hp, 0.0f, 1.0f) : 0.0f,
                leader};
            fit_text(view.name, static_cast<int16_t>(width - (leader ? px(CROWN) + px(PAD) / 2 : 0)));
            fit_text(view.job, static_cast<int16_t>(width - view.level.width() - px(PAD) / 2));
            fit_text(view.map, width);
            views.push_back(std::move(view));
        }
    }

    void UIParty::layout_content()
    {
        const auto area = content();
        const int target = px(TARGET), gap = px(GAP);
        list = make_rect(area.l(), area.r(), area.t(), area.b() - target - gap);
        visible = static_cast<size_t>(std::max(1, (list.height() + px(CARD_GAP)) / (px(CARD) + px(CARD_GAP))));
        scroll.set_area(make_rect(list.r() - px(BAR), list.r(), list.t(),
            list.t() + static_cast<int>(visible) * (px(CARD) + px(CARD_GAP)) - px(CARD_GAP)));
        scroll.set_extent(party_members.size(), visible);

        // Footer: the invite field and Invite at the left, Create or Leave at the right.
        const int footer = area.b() - target;
        invite_box = make_rect(area.l(), area.l() + std::min<int>(px(FIELD_WIDTH), area.width() * 2 / 5), footer, area.b());
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        auto& invite = static_cast<PanelButton&>(*buttons.at(BT_INVITE));
        invite.set_area(rel(make_rect(invite_box.r() + gap, invite_box.r() + gap + invite.natural_width(), footer,
            area.b())));
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(BT_LEAVE).get())},
            rel(make_rect(area.l(), area.r(), footer, area.b())));
        PanelButton::place_row({static_cast<PanelButton*>(buttons.at(BT_CREATE).get())},
            rel(make_rect(area.l(), area.r(), footer, area.b())));
        const int text_top = invite_box.t() + (invite_box.height() - px(FIELD_TEXT)) / 2;
        invite_field.set_bounds(rel(make_rect(invite_box.l() + px(PAD), invite_box.r() - px(PAD), text_top,
            text_top + px(FIELD_TEXT))));
        invite_field.update(position);
        build_views();
        arrange();
    }

    void UIParty::arrange()
    {
        const bool in_party = party_id > 0;
        buttons.at(BT_CREATE)->set_active(!in_party);
        buttons.at(BT_LEAVE)->set_active(in_party);

        // Kick and Make Leader sit on the selected card while it is visible.
        const bool actions = shows_actions();
        const int slot = selected - static_cast<int>(first_row());
        const auto card = actions && slot >= 0 && slot < static_cast<int>(visible) ? row_rect(static_cast<size_t>(slot)) : Rect();
        auto& kick = static_cast<PanelButton&>(*buttons.at(BT_KICK));
        auto& lead = static_cast<PanelButton&>(*buttons.at(BT_LEAD));
        kick.set_active(!card.empty());
        lead.set_active(!card.empty());
        if (card.empty()) return;
        const int pad = px(PAD), width = kick.natural_width() + lead.natural_width() + px(GAP);
        const auto area = make_rect(card.r() - pad - width, card.r() - pad, card.t() + pad, card.b() - pad);
        PanelButton::place_row({&kick, &lead}, Rect(area.getlt() - position, area.getrb() - position));
    }

    Rectangle<int16_t> UIParty::row_rect(size_t slot) const
    {
        const int top = list.t() + static_cast<int>(slot) * (px(CARD) + px(CARD_GAP));
        return make_rect(list.l(), list.r() - px(BAR) - px(CARD_GAP), top, top + px(CARD));
    }

    Rectangle<int16_t> UIParty::hp_rect(const Rect& card, bool actions) const
    {
        const auto& kick = static_cast<const PanelButton&>(*buttons.at(BT_KICK));
        const auto& lead = static_cast<const PanelButton&>(*buttons.at(BT_LEAD));
        const int reserved = actions ? kick.natural_width() + lead.natural_width() + 2 * px(GAP) : 0;
        const int right = card.r() - px(PAD) - reserved;
        const int width = std::min<int>(px(HP_WIDTH), std::max(0, (right - card.l()) / 3));
        return make_rect(right - width, right, card.t() + px(PAD), card.b() - px(PAD));
    }

    Rectangle<int16_t> UIParty::text_rect(const Rect& card) const
    {
        // Every card leaves room for the actions, so names do not change width with the selection.
        const auto hp = hp_rect(card, is_leader());
        return make_rect(card.l() + px(PAD), hp.l() - px(PAD), card.t() + px(PAD), card.b() - px(PAD));
    }

    void UIParty::draw_content(float) const
    {
        const int line = px(LINE);
        for (size_t slot = 0; slot < visible && first_row() + slot < views.size(); ++slot)
        {
            const size_t index = first_row() + slot;
            const auto& view = views[index];
            const auto card = row_rect(slot);
            UIStyle::draw_rounded(make_rect(card.l(), card.r(), card.t() + 1, card.b() + 1), UIStyle::CARD_RADIUS,
                UIStyle::DIVIDER);
            UIStyle::draw_rounded(card, UIStyle::CARD_RADIUS, UIStyle::CARD);

            // Name and leader crown; level and job; map. Offline members are muted.
            const auto text = text_rect(card);
            const Color name_color = party_members[index].channel >= 0 ? UIStyle::TEXT : UIStyle::TEXT_MUTED;
            int y = text.t() + (text.height() - 3 * line) / 2;
            draw_text_in(view.name, make_rect(text.l(), text.r(), y, y + line), Text::LEFT, name_color);
            if (view.leader)
            {
                const int left = text.l() + view.name.width() + px(PAD) / 2, size = px(CROWN);
                UIIcons::draw_glyph_in(UIIcons::Glyph::CROWN, make_rect(left, left + size, y + (line - size) / 2,
                    y + (line + size) / 2), UIStyle::ORANGE);
            }
            y += line;
            draw_text_in(view.level, make_rect(text.l(), text.r(), y, y + line), Text::LEFT, UIStyle::ORANGE);
            draw_text_in(view.job, make_rect(text.l() + view.level.width() + px(PAD) / 2, text.r(), y, y + line),
                Text::LEFT, UIStyle::TEXT);
            y += line;
            draw_text_in(view.map, make_rect(text.l(), text.r(), y, y + line), Text::LEFT, UIStyle::TEXT_MUTED);

            const auto hp = hp_rect(card, is_leader());
            const int bar_top = hp.get_vertical().center() + px(2);
            draw_text_in(view.hp, make_rect(hp.l(), hp.r(), bar_top - line - px(2), bar_top - px(2)), Text::RIGHT,
                UIStyle::TEXT);
            UIStyle::draw_bar(make_rect(hp.l(), hp.r(), bar_top, bar_top + px(HP_HEIGHT)), UIStyle::KEY_RADIUS,
                view.hp_fraction, UIStyle::HP);
            if (static_cast<int>(index) == selected)
                UIStyle::draw_outline(card, UIStyle::CARD_RADIUS, px(2), UIStyle::ORANGE);
        }
        scroll.draw();
        if (views.empty())
            draw_text_in(empty_text, list, Text::CENTER, UIStyle::TEXT_MUTED);

        UIStyle::draw_rounded(invite_box, UIStyle::SLOT_RADIUS, UIStyle::CARD);
        if (invite_field.get_state() == Textfield::FOCUSED)
            UIStyle::draw_outline(invite_box, UIStyle::SLOT_RADIUS, 2, UIStyle::STEEL);
        invite_field.draw(position);
        if (invite_field.get_text().empty() && invite_field.get_state() != Textfield::FOCUSED)
            draw_text_in(invite_hint, make_rect(invite_box.l() + px(PAD), invite_box.r(), invite_box.t(), invite_box.b()),
                Text::LEFT, UIStyle::TEXT_MUTED);
    }

    UIElement::CursorResult UIParty::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
        {
            arrange();
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        if (invite_field.get_state() != Textfield::DISABLED)
        {
            // The whole 44 px box focuses the field, whose own bounds are one text line.
            const auto text = invite_field.get_bounds();
            const Point<int16_t> probe = invite_box.contains(cursorpos) ?
                Point<int16_t>(text.get_horizontal().center(), text.get_vertical().center()) : cursorpos;
            if (const auto state = invite_field.send_cursor(probe, down); state != Cursor::IDLE)
                return {state, true};
        }
        // Buttons on the selected card take the press before the card does.
        for (const uint16_t id : {BT_KICK, BT_LEAD})
            if (buttons.at(id)->is_active() && buttons.at(id)->bounds(position).contains(cursorpos))
                return UIPanel::send_window_cursor(down, cursorpos);
        for (size_t slot = 0; slot < visible && first_row() + slot < views.size(); ++slot)
        {
            if (!row_rect(slot).contains(cursorpos)) continue;
            const uint64_t press = UI::get().get_cursor_press_id();
            if (down && press != row_press)
            {
                row_press = press;
                select_member(static_cast<int>(first_row() + slot));
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIParty::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (scroll.cursor(cursorpos, down))
            return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    Button::State UIParty::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        switch (id)
        {
        case BT_KICK:
        case BT_LEAD:
        {
            if (!shows_actions()) break;
            const auto& member = party_members[selected];
            if (id == BT_LEAD)
            {
                ChangePartyLeaderPacket(member.id).dispatch();
                send_status_line("[Party] Sent leader change request for " + member.name + ".");
            }
            else
            {
                ExpelFromPartyPacket(member.id).dispatch();
                send_status_line("[Party] Sent expel request for " + member.name + ".");
            }
            break;
        }
        case BT_CREATE:
            if (party_id > 0) break;
            CreatePartyPacket().dispatch();
            send_status_line("[Party] Sent create request.");
            break;
        case BT_LEAVE:
            if (party_id <= 0) break;
            LeavePartyPacket().dispatch();
            send_status_line("[Party] Sent leave request.");
            break;
        case BT_INVITE:
            send_invite();
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIParty::send_invite()
    {
        const std::string name = trim(invite_field.get_text());
        if (name.empty())
        {
            send_status_line("[Party] Enter a character name to invite.");
            return;
        }

        InviteToPartyPacket(name).dispatch();
        send_status_line("[Party] Sent invite request to " + name + ".");
        invite_field.change_text("");
    }
}
