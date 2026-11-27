#include "UIStatusMessenger.h"

#include "../UI.h"
#include "../Components/AreaButton.h"
#include "../Components/TextFit.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Net/Packets/GameplayPackets.h"
#include "../../Constants.h"

#include "UIParty.h"
#include "UIStatusBar.h"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t PAD = 8;
        // Toast bubble padding, corner radius, and shadow drop in CSS px.
        constexpr double TOAST_PAD_X = 16;
        constexpr double TOAST_PAD_Y = 8;
        constexpr double TOAST_RADIUS = 12;
        constexpr double TOAST_DROP = 2;
        // The soft shadow under a bubble: black at 18 %.
        constexpr Color TOAST_SHADOW{0x0000002Eu};
        constexpr int16_t GAP = 4;
        constexpr int16_t TITLE_HEIGHT = 18;
        constexpr int16_t MESSAGE_HEIGHT = 14;
        constexpr int16_t MIN_BUTTON_HEIGHT = 22;
        constexpr int16_t MAX_BUTTON_HEIGHT = 32;

        Color faded(const Color& color, float opacity)
        {
            return {color.r(), color.g(), color.b(), color.a() * opacity};
        }
    }

    StatusInfo::StatusInfo(const std::string& str, Text::Color)
        : full(str), text(Text::A12M, Text::LEFT, Text::WHITE, str)
    {
        opacity.set(1.0f);
    }

    void StatusInfo::fit(int16_t max_width)
    {
        if (max_width == fitted) return;
        fitted = max_width;
        text.change_text(full);
        fit_text(text, static_cast<int16_t>(max_width - 2 * Constants::ui_pixels(TOAST_PAD_X)));
    }

    int16_t StatusInfo::width() const
    {
        return static_cast<int16_t>(text.width() + 2 * Constants::ui_pixels(TOAST_PAD_X));
    }

    int16_t StatusInfo::height() const
    {
        return static_cast<int16_t>(text.height() + 2 * Constants::ui_pixels(TOAST_PAD_Y) +
            Constants::ui_pixels(TOAST_DROP));
    }

    void StatusInfo::draw(Point<int16_t> position, float alpha) const
    {
        if (text.empty()) return;
        const float interopc = opacity.get(alpha);
        const int16_t drop = Constants::ui_pixels(TOAST_DROP), radius = Constants::ui_pixels(TOAST_RADIUS);
        const Rectangle<int16_t> bubble(position, position + Point<int16_t>(width(), height() - drop));
        UIStyle::draw_rounded({bubble.l(), bubble.r(), static_cast<int16_t>(bubble.t() + drop),
            static_cast<int16_t>(bubble.b() + drop)}, radius, faded(TOAST_SHADOW, interopc));
        UIStyle::draw_rounded(bubble, radius, faded(UIStyle::CARD, interopc));
        draw_text_in(text, bubble, Text::CENTER, faded(UIStyle::TEXT, interopc));
    }

    bool StatusInfo::update()
    {
        constexpr float FADE_STEP = Constants::TIMESTEP * 1.0f / FADE_DURATION;

        age += Constants::TIMESTEP;
        opacity -= age > HOLD_DURATION ? FADE_STEP : 0.0f;
        return opacity.last() < FADE_STEP;
    }


    UIStatusMessenger::UIStatusMessenger()
        : UIWindow(Point<int16_t>()),
          has_party_invite(false),
          pending_party_invite_id(-1),
          invite_title(Text::A12B, Text::LEFT, Text::YELLOW, "Party Invitation"),
          invite_message(Text::A11M, Text::LEFT, Text::WHITE)
    {
        buttons[BT_ACCEPT] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());
        buttons[BT_DECLINE] = std::make_unique<AreaButton>(Point<int16_t>(), Point<int16_t>());

        button_labels[BT_ACCEPT] = Text(Text::A11M, Text::CENTER, Text::WHITE, "Accept");
        button_labels[BT_DECLINE] = Text(Text::A11M, Text::CENTER, Text::WHITE, "Decline");

        set_invite_buttons_active(false);
        update_layout();
    }

    void UIStatusMessenger::draw(float inter) const
    {
        // Newest message at the bottom of the rect; the invitation, when shown, owns the top.
        const int16_t limit = has_party_invite ? static_cast<int16_t>(position.y() + dimension.y() + GAP) : toast_area.t();
        int16_t bottom = toast_area.b();
        for (const StatusInfo& info : statusinfos)
        {
            const auto top = static_cast<int16_t>(bottom - info.height());
            if (top < limit) break;
            info.draw({static_cast<int16_t>(toast_area.get_horizontal().center() - info.width() / 2), top}, inter);
            bottom = static_cast<int16_t>(top - GAP);
        }

        if (has_party_invite)
        {
            draw_party_invite();
        }
    }

    void UIStatusMessenger::update()
    {
        update_layout();
        for (auto iter = statusinfos.begin(); iter != statusinfos.end();)
        {
            if (iter->update())
            {
                iter = statusinfos.erase(iter);
            }
            else
            {
                ++iter;
            }
        }
    }

    void UIStatusMessenger::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    void UIStatusMessenger::show_status(Text::Color color, const std::string& message)
    {
        statusinfos.push_front({ message, color });
        statusinfos.front().fit(toast_area.width());

        if (statusinfos.size() > MAX_MESSAGES)
            statusinfos.pop_back();
    }

    void UIStatusMessenger::show_party_invite(int32_t party_id, const std::string& inviter)
    {
        pending_party_invite_id = party_id;
        pending_party_inviter = inviter;
        has_party_invite = true;

        invite_text = (inviter.empty() ? "Someone" : inviter) + " invited you to join a party.";
        set_invite_buttons_active(true);
        update_layout(true);
    }

    void UIStatusMessenger::clear_party_invite()
    {
        has_party_invite = false;
        pending_party_invite_id = -1;
        pending_party_inviter.clear();
        invite_text.clear();
        invite_message.change_text("");
        set_invite_buttons_active(false);
    }

    void UIStatusMessenger::set_invite_buttons_active(bool active)
    {
        for (auto id : {BT_ACCEPT, BT_DECLINE})
        {
            buttons.at(id)->set_active(active);
            buttons.at(id)->set_state(Button::NORMAL);
        }
    }

    bool UIStatusMessenger::is_in_range(Point<int16_t> cursorpos) const
    {
        return has_party_invite && get_bounds().contains(cursorpos);
    }

    bool UIStatusMessenger::remove_window_cursor(bool clicked, Point<int16_t> cursorpos)
    {
        UIWindow::remove_window_cursor(clicked, cursorpos);
        return false;
    }

    Button::State UIStatusMessenger::button_pressed(uint16_t buttonid)
    {
        if (!has_party_invite)
        {
            return Button::NORMAL;
        }

        std::string inviter = pending_party_inviter;
        if (buttonid == BT_ACCEPT)
        {
            if (pending_party_invite_id > 0)
            {
                JoinPartyPacket(pending_party_invite_id).dispatch();
            }

            if (auto statusbar = UI::get().get_element<UIStatusbar>())
            {
                statusbar->send_chatline("[Party] Sent invitation accept request.", UIChatbar::YELLOW);
                statusbar->clear_pending_party_invite();
            }
            else
            {
                clear_party_invite();
            }
        }
        else if (buttonid == BT_DECLINE)
        {
            if (!inviter.empty())
            {
                DenyPartyInvitePacket(inviter).dispatch();
            }

            if (auto statusbar = UI::get().get_element<UIStatusbar>())
            {
                if (!inviter.empty())
                {
                    statusbar->send_chatline("[Party] Declined invitation from " + inviter + ".", UIChatbar::YELLOW);
                }
                statusbar->clear_pending_party_invite();
            }
            else
            {
                clear_party_invite();
            }
        }

        return Button::PRESSED;
    }

    void UIStatusMessenger::update_layout(bool force)
    {
        const auto& usable = Constants::usable_ui();
        auto area = UnifiedHudLayout::current().notifications;
        if (area.empty())
        {
            // No room in the HUD layout: keep the invitation reachable at the top of the screen.
            const auto width = std::min<int16_t>(INVITE_WIDTH, usable.width());
            const auto left = static_cast<int16_t>(usable.get_horizontal().center() - width / 2);
            area = {left, static_cast<int16_t>(left + width), usable.t(),
                static_cast<int16_t>(usable.t() + std::min<int16_t>(INVITE_HEIGHT, usable.height()))};
        }
        if (area == toast_area && !force) return;
        toast_area = area;

        const auto width = std::min<int16_t>(INVITE_WIDTH, area.width());
        position = {static_cast<int16_t>(area.get_horizontal().center() - width / 2), area.t()};
        dimension = {width, std::min<int16_t>(INVITE_HEIGHT, area.height())};
        for (auto& info : statusinfos) info.fit(area.width());

        const auto button_height = std::clamp<int16_t>(dimension.y() - 2 * PAD - TITLE_HEIGHT - MESSAGE_HEIGHT - PAD,
            MIN_BUTTON_HEIGHT, MAX_BUTTON_HEIGHT);
        const auto button_width = static_cast<int16_t>(std::max(1, (width - 3 * PAD) / 2));
        const auto top = static_cast<int16_t>(dimension.y() - PAD - button_height);
        for (auto id : {BT_ACCEPT, BT_DECLINE})
        {
            auto& button = static_cast<AreaButton&>(*buttons.at(id));
            button.set_position({static_cast<int16_t>(PAD + (id == BT_ACCEPT ? 0 : button_width + PAD)), top});
            button.set_size({button_width, button_height});
        }
        invite_message.change_text(invite_text);
        fit_text(invite_message, static_cast<int16_t>(width - 2 * PAD));
    }

    void UIStatusMessenger::draw_party_invite() const
    {
        UIStyle::draw_rounded(get_bounds(), UIStyle::CARD_RADIUS, UIStyle::HUD_STRONG);
        invite_title.draw(position + Point<int16_t>(PAD, PAD));
        invite_message.draw(position + Point<int16_t>(PAD, PAD + TITLE_HEIGHT));

        draw_button(BT_ACCEPT);
        draw_button(BT_DECLINE);
    }

    void UIStatusMessenger::draw_button(uint16_t id) const
    {
        const auto& button = buttons.at(id);
        if (!button->is_active()) return;
        const auto face = button->bounds(position);
        const auto state = button->get_state();
        const Color base = id == BT_ACCEPT ? UIStyle::ORANGE : UIStyle::STEEL;
        UIStyle::draw_rounded(face, UIStyle::CARD_RADIUS, state == Button::PRESSED ? UIStyle::shade(base, -0.10f) :
            state == Button::MOUSEOVER ? UIStyle::shade(base, 0.06f) : base);
        draw_text_in(button_labels.at(id), face, Text::CENTER);
    }
}
