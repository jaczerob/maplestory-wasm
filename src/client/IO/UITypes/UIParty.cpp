#include "UIParty.h"

#include "UIStatusBar.h"
#include "../UI.h"
#include "../Components/ActionButton.h"
#include "../Components/TextFit.h"
#include "../../Character/Job.h"
#include "../../Constants.h"
#include "../../Gameplay/Stage.h"
#include "../../Net/Packets/GameplayPackets.h"

#include <algorithm>
#include <array>

namespace jrc
{
    namespace
    {
        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
        constexpr double TARGET = 44;
        constexpr double GAP = 8;
        constexpr double PAD = 6;
        constexpr double BUTTON_WIDTH = 48;
        constexpr double CONTROLS_WIDTH = 216;
        constexpr double SIDE_BY_SIDE = 460;
        constexpr double MIN_TEXT = 40;
        constexpr double BAR = 10;
        constexpr double TOUCH_BAR = 20;
        constexpr double HP_HEIGHT = 14;
        constexpr double INFO_HEIGHT = 32;
        constexpr double PENDING_HEIGHT = 16;
        constexpr double TEXT_HEIGHT = 16;

        int16_t px(double css) { return Constants::ui_pixels(css); }
        int16_t button_height() { return static_cast<int16_t>(px(TARGET) + PanelButton::LABEL_HEIGHT); }
        int16_t bar_width() { return Constants::touch_first() ? px(TOUCH_BAR) : px(BAR); }

        Rectangle<int16_t> rect(int16_t left, int16_t right, int16_t top, int16_t bottom)
        {
            return {left, std::max(left, right), top, std::max(top, bottom)};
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

        std::string resolve_leader_name(int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members)
        {
            for (const UIChatbar::PartyMember& member : members)
                if (member.id == leader_id && !member.name.empty())
                    return member.name;
            return "Unknown";
        }
    }

    UIParty::UIParty()
        : UIPanel("Party"),
          invite_hint(Text::A11M, Text::LEFT, Text::LIGHTGREY, "Character name", 0, false),
          badge(Text::A11B, Text::CENTER, Text::BLACK, "Leader", 0, false)
    {
        buttons[BT_CREATE] = std::make_unique<ActionButton>(UIIcons::Glyph::PLUS, "Create");
        buttons[BT_LEAVE] = std::make_unique<ActionButton>(UIIcons::Glyph::QUIT, "Leave");
        buttons[BT_ACCEPT] = std::make_unique<ActionButton>(UIIcons::Glyph::PARTY, "Accept");
        buttons[BT_DENY] = std::make_unique<ActionButton>(UIIcons::Glyph::CLOSE, "Deny");
        buttons[BT_INVITE] = std::make_unique<ActionButton>(UIIcons::Glyph::TALK, "Invite");
        for (size_t slot = 0; slot < PARTY_SIZE; ++slot)
        {
            buttons[BT_KICK0 + slot] = std::make_unique<ActionButton>(UIIcons::Glyph::CLOSE, "Kick");
            buttons[BT_LEAD0 + slot] = std::make_unique<ActionButton>(UIIcons::Glyph::PARTY, "Lead");
        }

        // Typed invite names stay in the field; the name is sent on Enter or Invite.
        invite_field = Textfield(Text::A11M, Text::LEFT, Text::WHITE, {}, 13);
        invite_field.set_browser_input(Textfield::BrowserInput::Text);
        invite_field.set_state(Textfield::NORMAL);
        invite_field.set_enter_callback([this](std::string) { send_invite(); });

        if (auto statusbar = UI::get().get_element<UIStatusbar>())
        {
            set_party_state(statusbar->get_party_id(), statusbar->get_party_leader_id(), statusbar->get_party_members());
            if (statusbar->get_pending_party_invite_id() > 0)
                set_pending_party_invite(statusbar->get_pending_party_invite_id(), statusbar->get_pending_party_inviter());
        }

        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIParty::update()
    {
        UIPanel::update();
        invite_field.update(position);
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

    void UIParty::set_pending_party_invite(int32_t in_party_id, const std::string& inviter)
    {
        pending_party_invite_id = in_party_id;
        pending_party_inviter = inviter;
        sync();
    }

    void UIParty::clear_pending_party_invite()
    {
        pending_party_invite_id = -1;
        pending_party_inviter.clear();
        sync();
    }

    void UIParty::set_party_state(int32_t in_party_id, int32_t leader_id, const std::vector<UIChatbar::PartyMember>& members)
    {
        party_id = in_party_id;
        party_leader_id = leader_id;
        party_members = members;
        if (pending_party_invite_id == in_party_id)
            clear_pending_party_invite();
        else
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

    int16_t UIParty::text_width() const
    {
        return std::max<int16_t>(px(MIN_TEXT), controls.width());
    }

    void UIParty::sync()
    {
        build_views();
        scroll.set_extent(party_members.size(), visible);
        arrange();
    }

    void UIParty::build_views()
    {
        party_info = Text(Text::A11M, Text::LEFT, Text::WHITE, party_id > 0 ?
            "Leader: " + resolve_leader_name(party_leader_id, party_members) + "  Members: " +
            std::to_string(party_members.size()) : "Not currently in a party", text_width(), false);
        invite_info = Text(Text::A11M, Text::LEFT, Text::YELLOW, pending_party_invite_id > 0 ?
            "Pending invite: " + pending_party_inviter : "Pending invite: none", text_width(), false);

        // Names leave room for the leader badge, and for the Kick and Lead buttons when they show.
        const int16_t row_width = row_rect(0).width() - 2 * px(PAD);
        const int16_t text_room = std::max<int16_t>(px(MIN_TEXT),
            row_width - (is_leader() ? 2 * px(BUTTON_WIDTH) + px(GAP) : 0));
        views.clear();
        for (const auto& member : party_members)
        {
            const bool leader = member.id == party_leader_id;
            MemberView view{
                Text(Text::A12B, Text::LEFT, member.channel >= 0 ? Text::WHITE : Text::LIGHTGREY, member.name, 0, false),
                Text(Text::A11M, Text::LEFT, Text::LIGHTGREY,
                    Job(static_cast<uint16_t>(member.job_id)).get_name() + "  Lv." + std::to_string(member.level), 0, false),
                Text(Text::A11M, Text::CENTER, Text::WHITE,
                    member.max_hp > 0 ? std::to_string(member.hp) + "/" + std::to_string(member.max_hp) : "", 0, false),
                member.max_hp > 0 ? std::clamp(static_cast<float>(member.hp) / member.max_hp, 0.0f, 1.0f) : 0.0f,
                leader};
            fit_text(view.name, text_room - (leader ? badge.width() + 3 * px(PAD) : 0));
            fit_text(view.detail, text_room);
            views.push_back(std::move(view));
        }
    }

    void UIParty::arrange()
    {
        const int16_t width = px(BUTTON_WIDTH), gap = px(GAP);
        const auto place = [this](uint16_t id, const Rectangle<int16_t>& screen, bool shown) {
            auto& button = static_cast<PanelButton&>(*buttons.at(id));
            button.set_area({screen.getlt() - position, screen.getrb() - position});
            button.set_active(shown);
        };

        const int16_t invite_top = controls.t() + px(INFO_HEIGHT) + px(PENDING_HEIGHT) + gap / 2;
        const int16_t actions_top = invite_top + button_height() + gap / 2;
        const bool in_party = party_id > 0;
        const std::array<bool, 4> shown = {!in_party, in_party, pending_party_invite_id > 0, !pending_party_inviter.empty()};
        int16_t left = controls.l();
        for (uint16_t id = BT_CREATE; id <= BT_DENY; ++id)
        {
            place(id, rect(left, left + width, actions_top, actions_top + button_height()), shown[id - BT_CREATE]);
            if (shown[id - BT_CREATE]) left += width + gap;
        }
        place(BT_INVITE, rect(controls.r() - width, controls.r(), invite_top, invite_top + button_height()), true);

        const bool leader = is_leader();
        for (size_t slot = 0; slot < PARTY_SIZE; ++slot)
        {
            const size_t index = first_row() + slot;
            const bool shown_row = leader && slot < visible && index < party_members.size() &&
                !Stage::get().is_player(party_members[index].id);
            const auto row = row_rect(slot);
            const int16_t right = row.r() - px(PAD);
            const int16_t top = row.t() + (row.height() - button_height()) / 2;
            place(BT_KICK0 + slot, rect(right - width, right, top, top + button_height()), shown_row);
            place(BT_LEAD0 + slot, rect(right - 2 * width - gap, right - width - gap, top, top + button_height()), shown_row);
        }

        const int16_t field_height = px(TARGET);
        invite_box = rect(controls.l(), controls.r() - width - gap, invite_top, invite_top + field_height);
        const int16_t inset = px(PAD), text_top = invite_box.t() + (field_height - px(TEXT_HEIGHT)) / 2;
        invite_field.set_bounds({Point<int16_t>(invite_box.l() + inset, text_top) - position,
            Point<int16_t>(invite_box.r() - inset, text_top + px(TEXT_HEIGHT)) - position});
        invite_field.update(position);
    }

    void UIParty::layout_content()
    {
        const auto area = content();
        const int16_t gap = px(GAP);
        if (area.width() >= px(SIDE_BY_SIDE))
        {
            controls = rect(area.r() - px(CONTROLS_WIDTH), area.r(), area.t(), area.b());
            list = rect(area.l(), controls.l() - gap, area.t(), area.b());
        }
        else
        {
            const int16_t controls_height = px(INFO_HEIGHT) + px(PENDING_HEIGHT) + gap + 2 * button_height();
            controls = rect(area.l(), area.r(), area.b() - controls_height, area.b());
            list = rect(area.l(), area.r(), area.t(), controls.t() - gap);
        }
        visible = std::clamp<size_t>(static_cast<size_t>(std::max(0, list.height() - 2 * px(PAD)) / row_rect(0).height()), 1, PARTY_SIZE);
        scroll.set_area(rect(list.r() - px(PAD) / 2 - bar_width(), list.r() - px(PAD) / 2, list.t() + px(PAD), list.b() - px(PAD)));
        scroll.set_extent(party_members.size(), visible);
        build_views();
        arrange();
    }

    Rectangle<int16_t> UIParty::row_rect(size_t slot) const
    {
        const int16_t pad = px(PAD), height = static_cast<int16_t>(button_height() + px(4));
        const int16_t top = list.t() + pad + static_cast<int16_t>(slot) * height;
        return rect(list.l() + pad, list.r() - pad - bar_width() - pad / 2, top, top + height);
    }

    void UIParty::draw_content(float) const
    {
        UIStyle::draw_panel(list, UIStyle::CELL_RADIUS, UIStyle::CELL, UIStyle::BAR_BORDER);
        const int16_t pad = px(PAD);
        for (size_t slot = 0; slot < visible && first_row() + slot < views.size(); ++slot)
        {
            const auto& view = views[first_row() + slot];
            const auto row = row_rect(slot);
            const Rectangle<int16_t> box(row.l(), row.r(), row.t() + 2, row.b() - 2);
            UIStyle::draw_panel(box, UIStyle::CELL_RADIUS, UIStyle::PANEL, view.leader ? UIStyle::PANEL_BORDER : UIStyle::BAR_BORDER);

            const int16_t left = box.l() + pad, top = box.t() + px(4);
            view.name.draw({left, top});
            if (view.leader)
            {
                const int16_t badge_left = left + view.name.width() + pad;
                const Rectangle<int16_t> pill(badge_left, badge_left + badge.width() + 2 * px(4), top,
                    top + badge.height() + 2);
                UIStyle::draw_panel(pill, pill.height() / 2, UIStyle::PANEL_BORDER, UIStyle::PANEL_BORDER);
                badge.draw({static_cast<int16_t>(pill.get_horizontal().center()), static_cast<int16_t>(pill.t() + 1)});
            }
            view.detail.draw({left, static_cast<int16_t>(top + view.name.height() + 1)});

            const int16_t bar_top = box.b() - px(4) - px(HP_HEIGHT);
            const int16_t bar_right = box.r() - pad - (is_leader() ? 2 * px(BUTTON_WIDTH) + px(GAP) + pad : 0);
            const Rectangle<int16_t> bar(left, std::max<int16_t>(left, bar_right), bar_top, bar_top + px(HP_HEIGHT));
            UIStyle::draw_bar(bar, view.hp_fraction, UIStyle::HP_FILL);
            view.hp.draw({static_cast<int16_t>(bar.get_horizontal().center()),
                static_cast<int16_t>(bar.get_vertical().center() - view.hp.height() / 2)});
        }
        scroll.draw();
        if (views.empty())
        {
            Text empty(Text::A12M, Text::CENTER, Text::LIGHTGREY, "No party members.",
                std::max<int16_t>(px(MIN_TEXT), list.width() - 2 * pad), false);
            empty.draw({static_cast<int16_t>(list.get_horizontal().center()),
                static_cast<int16_t>(list.get_vertical().center() - empty.height() / 2)});
        }

        party_info.draw(controls.getlt());
        invite_info.draw({controls.l(), static_cast<int16_t>(controls.t() + px(INFO_HEIGHT))});
        UIStyle::draw_panel(invite_box, UIStyle::CELL_RADIUS, UIStyle::BAR_TRACK,
            invite_field.get_state() == Textfield::FOCUSED ? UIStyle::ACCENT : UIStyle::BAR_BORDER);
        invite_field.draw(position);
        if (invite_field.get_text().empty() && invite_field.get_state() != Textfield::FOCUSED)
            invite_hint.draw({static_cast<int16_t>(invite_box.l() + pad),
                static_cast<int16_t>(invite_box.get_vertical().center() - invite_hint.height() / 2)});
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
        if (id >= BT_KICK0)
        {
            const bool lead = id >= BT_LEAD0;
            const size_t index = first_row() + (id - (lead ? BT_LEAD0 : BT_KICK0));
            if (!is_leader() || index >= party_members.size() || Stage::get().is_player(party_members[index].id))
                return Button::NORMAL;
            const auto& member = party_members[index];
            if (lead)
            {
                ChangePartyLeaderPacket(member.id).dispatch();
                send_status_line("[Party] Sent leader change request for " + member.name + ".");
            }
            else
            {
                ExpelFromPartyPacket(member.id).dispatch();
                send_status_line("[Party] Sent expel request for " + member.name + ".");
            }
            return Button::NORMAL;
        }

        switch (id)
        {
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
        case BT_ACCEPT:
            if (pending_party_invite_id > 0)
            {
                JoinPartyPacket(pending_party_invite_id).dispatch();
                send_status_line("[Party] Sent invitation accept request.");
                if (auto statusbar = UI::get().get_element<UIStatusbar>())
                    statusbar->clear_pending_party_invite();
            }
            else
                send_status_line("[Party] There is no pending invitation.");
            break;
        case BT_DENY:
            if (!pending_party_inviter.empty())
            {
                DenyPartyInvitePacket(pending_party_inviter).dispatch();
                send_status_line("[Party] Declined invitation from " + pending_party_inviter + ".");
                if (auto statusbar = UI::get().get_element<UIStatusbar>())
                    statusbar->clear_pending_party_invite();
            }
            else
                send_status_line("[Party] There is no pending invitation.");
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
