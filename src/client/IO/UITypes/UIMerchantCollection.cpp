#ifdef KITTY_TYPED_GAME
#include "UIMerchantCollection.h"

#include "../UI.h"
#include "../Components/PanelControls.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Net/Handlers/MessagingHandlers.h"

namespace jrc
{
    namespace
    {
        using Rect = Rectangle<int16_t>;

        // CSS pixel metrics; Constants::ui_pixels scales them with the UI.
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
    }

    UIMerchantCollection::UIMerchantCollection(player_shop::Collection collection)
        : UIPanel("Fredrick"), shown(std::move(collection)), earnings(Text::A12B, Text::LEFT, Text::WHITE),
          note(Text::A12M, Text::RIGHT, Text::WHITE), empty_text(Text::A11M, Text::CENTER, Text::WHITE, "No unsold items")
    {
        buttons[BT_COLLECT] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Collect");
        refresh();
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMerchantCollection::update()
    {
        UIPanel::update();
        if (!rows_stale) return;
        rows_stale = false;
        std::vector<PanelList::Row> rows;
        for (const auto& [id, quantity] : shown.items) rows.push_back(PanelList::item(id, quantity > 1 ? quantity : 0));
        items.set_rows(rows);
    }

    void UIMerchantCollection::refresh()
    {
        static_cast<PanelButton&>(*buttons.at(BT_COLLECT)).set_enabled(!pending && !empty());
        auto text = !message.empty() ? message : empty() ? "Nothing to collect." : "Collect takes everything at once.";
        if (text == note_text) return;
        note_text = std::move(text);
        fit_labels();
    }

    // The labels keep their full text; each draws shortened to its row.
    void UIMerchantCollection::fit_labels()
    {
        earnings.change_text("Earnings: " + PanelList::mesos(shown.meso));
        fit_text(earnings, earnings_row.width());
        note.change_text(note_text);
        fit_text(note, header_actions().width());
    }

    void UIMerchantCollection::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP), label = px(LABEL);
        const auto area = body();
        pane = make_rect(area.l() + pad, area.r() - pad, area.t() + pad, area.b() - pad);
        earnings_row = make_rect(pane.l(), pane.r(), pane.t(), pane.t() + label);
        const auto footer = make_rect(pane.l(), pane.r(), pane.b() - target, pane.b());
        PanelButton::place_row({static_cast<PanelButton*>(buttons[BT_COLLECT].get())},
            Rect(footer.getlt() - position, footer.getrb() - position));
        items.set_area(make_rect(pane.l(), pane.r(), earnings_row.b() + gap, footer.t() - gap));
        fit_labels();
    }

    void UIMerchantCollection::draw_content(float) const
    {
        draw_text_in(earnings, earnings_row, Text::LEFT, UIStyle::TEXT);
        items.draw();
        if (shown.items.empty())
            draw_text_in(empty_text, make_rect(pane.l(), pane.r(), earnings_row.b(), buttons.at(BT_COLLECT)->bounds(position).t()),
                Text::CENTER, UIStyle::TEXT_MUTED);
        draw_text_in(note, header_actions(), Text::RIGHT, refused ? UIStyle::HP : UIStyle::NAV_TEXT);
    }

    UIElement::CursorResult UIMerchantCollection::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        if (items.cursor(cursorpos, down)) return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        if (const int row = items.row_at(cursorpos); row >= 0)
        {
            UI::get().show_item(Tooltip::SHOP, shown.items[row].first);
            return {Cursor::IDLE, true};
        }
        UI::get().clear_tooltip(Tooltip::SHOP);
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIMerchantCollection::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (items.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIMerchantCollection::send_scroll(double yoffset)
    {
        if (pane.contains(last_cursor)) items.scroll_wheel(yoffset);
    }

    Button::State UIMerchantCollection::button_pressed(uint16_t id)
    {
        const auto& pressed = buttons.at(id);
        if (!active || id != BT_COLLECT || pressed->get_state() == Button::DISABLED) return Button::NORMAL;
        pending = player_shop::claim();
        refused = !pending;
        message = pending ? "Sending..." : "The claim could not be sent.";
        refresh();
        return pressed->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    void UIMerchantCollection::result(uint64_t request, const std::string& text)
    {
        if (!pending || request != pending) return;
        pending = 0;
        if (text.empty())
        {
            messaging::show_status(Text::WHITE, "You collected your merchant's items and mesos.");
            hide();
            return;
        }
        refused = true;
        message = text;
        refresh();
    }

    void UIMerchantCollection::hide()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        pending = 0;
        UIPanel::close();
    }
}
#endif
