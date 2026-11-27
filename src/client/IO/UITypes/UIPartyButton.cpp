#include "UIPartyButton.h"

#include "UIStatusBar.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Net/Packets/GameplayPackets.h"

namespace jrc
{
    namespace
    {
        constexpr const char* LABELS[UIPartyButton::NUM_ITEMS] = {"Create", "Party", "Invite", "Leave"};
        // CSS px: the party circle, the visible menu button height, and the gap between rows.
        constexpr double CIRCLE = 40;
        constexpr double BUTTON = 32;
        constexpr double GAP = 4;

        void send_status_line(const std::string& line)
        {
            if (auto statusbar = UI::get().get_element<UIStatusbar>())
                statusbar->send_chatline(line, UIChatbar::YELLOW);
        }
    }

    std::vector<UIPartyButton::Item> UIPartyButton::items(bool in_party)
    {
        if (in_party) return {PARTY, INVITE, LEAVE};
        return {CREATE};
    }

    UIPartyButton::UIPartyButton(std::function<bool()> party) : UIElement({}, {}), in_party(std::move(party))
    {
        for (const auto* label : LABELS)
            labels.emplace_back(Text::A12B, Text::LEFT, Text::WHITE, label);
        update_layout();
    }

    void UIPartyButton::draw(float) const
    {
        if (button.empty()) return;
        // A 40 px circle inside the (touch-sized) hit box.
        const auto circle = UIIcons::centered_square(button, Constants::hud_pixels(CIRCLE));
        UIStyle::draw_circle(circle, hovered ? UIStyle::shade(UIStyle::PARTY, 0.06f) : UIStyle::PARTY);
        UIIcons::draw_glyph(UIIcons::Glyph::PARTY, circle, Color::WHITE, true);
        if (!open) return;

        const auto shown = items(in_party());
        for (size_t i = 0; i < shown.size(); ++i)
        {
            const auto row = item_bounds(i);
            if (row.empty()) break;
            // The visible button is 32 px tall, centred in its (touch-sized) row.
            const auto height = std::min(row.height(), Constants::hud_pixels(BUTTON));
            const auto top = static_cast<int16_t>(row.t() + (row.height() - height) / 2);
            const Rectangle<int16_t> face(row.l(), row.r(), top, static_cast<int16_t>(top + height));
            UIStyle::draw_rounded(face, UIStyle::SLOT_RADIUS, static_cast<int>(i) == hover_item ?
                UIStyle::shade(UIStyle::HUD_FILL, 0.06f) : UIStyle::HUD_FILL);
            draw_text_in(labels[shown[i]], face, Text::CENTER);
        }
    }

    Rectangle<int16_t> UIPartyButton::item_bounds(size_t index) const
    {
        const int gap = Constants::hud_pixels(GAP), rows = static_cast<int>(UnifiedHudLayout::PARTY_MENU_ROWS);
        const int height = (menu.height() - (rows - 1) * gap) / rows;
        const int top = menu.t() + static_cast<int>(index) * (height + gap);
        if (index >= UnifiedHudLayout::PARTY_MENU_ROWS || height <= 0) return {};
        return {menu.l(), menu.r(), static_cast<int16_t>(top), static_cast<int16_t>(top + height)};
    }

    int UIPartyButton::item_at(Point<int16_t> cursorpos) const
    {
        if (!open) return -1;
        const auto count = items(in_party()).size();
        for (size_t i = 0; i < count; ++i)
            if (item_bounds(i).contains(cursorpos)) return static_cast<int>(i);
        return -1;
    }

    void UIPartyButton::update()
    {
        UIElement::update();
        update_layout();
    }

    void UIPartyButton::update_screen(int16_t, int16_t)
    {
        update_layout();
    }

    bool UIPartyButton::is_in_range(Point<int16_t> cursorpos) const
    {
        return button.contains(cursorpos) || item_at(cursorpos) >= 0;
    }

    UIElement::CursorResult UIPartyButton::send_cursor(bool pressed, Point<int16_t> cursorpos)
    {
        hovered = button.contains(cursorpos);
        hover_item = item_at(cursorpos);
        if (!hovered && hover_item < 0) return {};
        const auto press = UI::get().get_cursor_press_id();
        if (pressed && press != last_press)
        {
            last_press = press;
            if (hovered) open = !open;
            else
            {
                open = false;
                choose(items(in_party())[hover_item]);
            }
        }
        return {pressed ? Cursor::CLICKING : Cursor::CANCLICK, true};
    }

    bool UIPartyButton::remove_cursor(bool clicked, Point<int16_t>)
    {
        // A press anywhere else closes the menu.
        if (clicked) open = false;
        hovered = false;
        hover_item = -1;
        return false;
    }

    UIElement::Type UIPartyButton::get_type() const
    {
        return TYPE;
    }

    void UIPartyButton::choose(Item item)
    {
        switch (item)
        {
        case CREATE:
            CreatePartyPacket().dispatch();
            send_status_line("[Party] Sent create request.");
            break;
        case LEAVE:
            LeavePartyPacket().dispatch();
            send_status_line("[Party] Sent leave request.");
            break;
        default:
            UI::get().send_menu(KeyAction::PARTY);
            break;
        }
    }

    void UIPartyButton::update_layout()
    {
        const auto layout = UnifiedHudLayout::current();
        button = layout.party_button;
        menu = layout.party_menu;
        if (button.empty()) open = false;
        position = {};
        dimension = {Constants::viewwidth(), Constants::viewheight()};
    }
}
