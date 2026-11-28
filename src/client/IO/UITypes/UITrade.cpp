#ifdef KITTY_TYPED_GAME
#include "UITrade.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Net/SocialState.h"
#include "../../Net/Trade.h"
#include "../../Net/Handlers/MessagingHandlers.h"

#include <algorithm>
#include <limits>

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI. One 52 px slot row stays visible
        // per side at 568x320.
        constexpr double TARGET = 44;
        constexpr double PAD = 12;
        constexpr double GAP = 4;
        constexpr double LABEL = 20;

        int16_t px(double css) { return Constants::ui_pixels(css); }

        Rect make_rect(int l, int r, int t, int b)
        {
            if (r <= l || b <= t) return {};
            return {static_cast<int16_t>(l), static_cast<int16_t>(r), static_cast<int16_t>(t), static_cast<int16_t>(b)};
        }

        std::vector<std::string> labels() { return {ITEM_TAB_LABELS.begin(), ITEM_TAB_LABELS.end()}; }

        std::string str(const char* text) { return text ? text : ""; }

        UITrade::Offer copy_offer(const kitty_game_v1_TradeOffer& offer, std::string name)
        {
            UITrade::Offer copy{std::move(name), offer.meso, offer.confirmed, {}};
            for (pb_size_t i = 0; i < offer.items_count; ++i) copy.items.emplace_back(offer.items[i].item_id, offer.items[i].quantity);
            return copy;
        }
    }

    UITrade::UITrade(const Inventory& in_inventory)
        : UIPanel("Trade", labels()), inventory(in_inventory), bag(in_inventory), note(Text::A12M, Text::RIGHT, Text::WHITE),
          empty_text(Text::A11M, Text::CENTER, Text::WHITE, "No offer yet")
    {
        for (auto& side : sides)
        {
            side.label = Text(Text::A12B, Text::LEFT, Text::WHITE);
            side.mesos = Text(Text::A11B, Text::RIGHT, Text::WHITE);
        }
        buttons[BT_OFFER] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Offer");
        buttons[BT_MESOS] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Mesos", PanelButton::SECONDARY);
        buttons[BT_CONFIRM] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Confirm");
        buttons[BT_CANCEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Cancel", PanelButton::TERTIARY);
        sync();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    // Copies the room; item icons load on the next update.
    void UITrade::sync()
    {
        const auto& trade = game::SocialState::get().trade();
        seen = game::SocialState::get().revision();
        room = trade.has_room;
        const auto& r = trade.room;
        partner_id = room ? r.partner_id : 0;
        const auto partner = str(r.partner_name);
        sides[PARTNER].offer = copy_offer(r.partner, partner_id ? partner : "Waiting for a partner");
        sides[OWN].offer = copy_offer(r.own, "You");
        icons_stale = true;
        refresh();
    }

    void UITrade::update()
    {
        UIPanel::update();
        if (seen != game::SocialState::get().revision()) sync();
        if (icons_stale)
        {
            icons_stale = false;
            for (auto& side : sides)
            {
                std::vector<SlotGrid::Slot> slots;
                for (const auto& [id, quantity] : side.offer.items) slots.push_back({ItemData::get(id).get_icon(false), quantity});
                side.grid.set_slots(slots);
            }
        }
        bag.update();
        refresh();
    }

    bool UITrade::locked() const { return own_offer().confirmed || partner_offer().confirmed; }

    // Button states and texts from the room, the bag selection and the pending command.
    void UITrade::refresh()
    {
        const auto button = [this](uint16_t id) -> PanelButton& { return static_cast<PanelButton&>(*buttons.at(id)); };
        const bool open = room && !pending && !locked();
        button(BT_OFFER).set_enabled(open && bag.selected() && own_offer().items.size() < trade::MAX_ITEMS);
        button(BT_MESOS).set_enabled(open && inventory.get_meso() > 0);
        button(BT_CONFIRM).set_enabled(room && !pending && partner_id && !own_offer().confirmed);

        for (auto& side : sides)
        {
            const auto label = side.offer.name + (side.offer.confirmed ? " - Confirmed" : "");
            if (side.label.get_text() != label) side.label.change_text(label);
            if (const auto mesos = PanelList::mesos(side.offer.meso); side.mesos.get_text() != mesos) side.mesos.change_text(mesos);
        }

        if (const auto text = message.empty() ? state_text() : message; text != note_text) show_note(text);
    }

    std::string UITrade::state_text() const
    {
        const auto& partner = partner_offer().name;
        if (!partner_id) return "Waiting for a partner to join.";
        if (own_offer().confirmed && partner_offer().confirmed) return "Completing the trade...";
        if (own_offer().confirmed) return "Waiting for " + partner + " to confirm.";
        if (partner_offer().confirmed) return partner + " confirmed. Confirm to trade.";
        return "Offer items or mesos, then confirm.";
    }

    // The header strip holds the note; the full text stays in note_text.
    void UITrade::show_note(const std::string& text)
    {
        note_text = text;
        note.change_text(text);
        fit_text(note, header_actions().width());
    }

    void UITrade::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto button = [this](uint16_t id) { return static_cast<PanelButton*>(buttons[id].get()); };
        const auto columns = panes({50, 50});
        offers = columns[0];
        bag.set_area(columns[1]);
        PanelButton::place_row({button(BT_MESOS)}, rel(bag.header()));
        PanelButton::place_row({button(BT_OFFER)}, rel(bag.footer()));

        // Partner above owner, each a label row over its slots, then Confirm and Cancel.
        const auto inner = make_rect(offers.l() + pad, offers.r() - pad, offers.t() + pad, offers.b() - pad);
        const auto footer = make_rect(inner.l(), inner.r(), inner.b() - target, inner.b());
        PanelButton::place_row({button(BT_CONFIRM), button(BT_CANCEL)}, rel(footer));
        const int half = (footer.t() - gap - inner.t() - gap) / 2;
        for (size_t i = 0; i < 2; ++i)
        {
            const int top = inner.t() + static_cast<int>(i) * (half + gap);
            sides[i].area = make_rect(inner.l(), inner.r(), top, top + half);
            sides[i].header = make_rect(inner.l(), inner.r(), top, top + px(LABEL));
            sides[i].grid.set_area(make_rect(inner.l(), inner.r(), sides[i].header.b() + gap / 2, top + half));
        }
        show_note(note_text);
    }

    void UITrade::draw_content(float) const
    {
        for (const auto& side : sides)
        {
            const auto colour = side.offer.confirmed ? UIStyle::PARTY : UIStyle::TEXT;
            draw_text_in(side.label, side.header, Text::LEFT, colour);
            draw_text_in(side.mesos, side.header, Text::RIGHT, UIStyle::ORANGE);
            side.grid.draw();
            if (side.offer.items.empty())
                draw_text_in(empty_text, make_rect(side.area.l(), side.area.r(), side.header.b(), side.area.b()), Text::CENTER,
                    UIStyle::TEXT_MUTED);
        }
        bag.draw(buttons.at(BT_MESOS)->bounds(position).l() - px(8));
        draw_text_in(note, header_actions(), Text::RIGHT, refused ? UIStyle::HP : UIStyle::NAV_TEXT);
    }

    void UITrade::tab_changed(size_t tab)
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        bag.set_tab(ITEM_TABS[tab]);
    }

    UIElement::CursorResult UITrade::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        for (auto* grid : {&sides[PARTNER].grid, &sides[OWN].grid, &bag.grid()})
            if (grid->cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};

        for (const auto& side : sides)
            if (const int slot = side.grid.slot_at(cursorpos); slot >= 0)
            {
                UI::get().show_item(Tooltip::SHOP, side.offer.items[slot].first);
                return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
            }

        if (const int slot = bag.grid().slot_at(cursorpos); slot >= 0)
        {
            if (!down)
            {
                UI::get().show_item(Tooltip::SHOP, bag.items()[slot].id);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second click on the selection offers it on desktop; touch requires Offer.
                row_press = press;
                const bool again = slot == bag.grid().selected();
                bag.grid().select(slot);
                refresh();
                if (again && !Constants::touch_first()) button_pressed(BT_OFFER);
            }
            return {Cursor::CLICKING, true};
        }
        UI::get().clear_tooltip(Tooltip::SHOP);
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UITrade::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        for (auto* grid : {&sides[PARTNER].grid, &sides[OWN].grid, &bag.grid()})
            if (grid->cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UITrade::send_scroll(double yoffset)
    {
        if (bag.area().contains(last_cursor)) bag.grid().scroll_wheel(yoffset);
        for (auto& side : sides)
            if (side.area.contains(last_cursor)) side.grid.scroll_wheel(yoffset);
    }

    Button::State UITrade::button_pressed(uint16_t id)
    {
        if (!active || buttons.at(id)->get_state() == Button::DISABLED) return Button::NORMAL;
        switch (id)
        {
        case BT_OFFER:
            if (const auto item = bag.selected()) sent(trade::offer_item(bag.tab(), item->slot, item->id));
            break;
        case BT_MESOS:
        {
            const auto most = static_cast<int32_t>(std::min<int64_t>(inventory.get_meso(), std::numeric_limits<int32_t>::max()));
            UI::get().emplace<UIEnterNumber>("How many mesos would you like to offer?", [](int32_t amount) {
                if (auto window = UI::get().get_element<UITrade>()) window->offer_meso(amount);
            }, 1, most, 1, 0, "Offer");
            break;
        }
        case BT_CONFIRM:
            sent(trade::confirm());
            break;
        case BT_CANCEL:
            close();
            break;
        default:
            break;
        }
        refresh();
        return Button::NORMAL;
    }

    void UITrade::offer_meso(int32_t amount)
    {
        if (active && room && !pending && !locked()) sent(trade::offer_meso(amount));
        refresh();
    }

    void UITrade::sent(uint64_t request)
    {
        pending = request;
        refused = !request;
        message = request ? "Sending..." : "The trade command could not be sent.";
    }

    void UITrade::result(uint64_t request, const std::string& text)
    {
        if (!pending || request != pending) return;
        pending = 0;
        refused = !text.empty();
        message = text;
        refresh();
    }

    void UITrade::notice(const std::string& text)
    {
        refused = false;
        message = text;
        refresh();
    }

    void UITrade::close()
    {
        if (room && active && !trade::cancel()) messaging::show_status(Text::RED, "The trade could not be cancelled.");
        hide();
    }

    void UITrade::hide()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        bag.grid().select(-1);
        pending = 0;
        UIPanel::close();
    }
}
#endif
