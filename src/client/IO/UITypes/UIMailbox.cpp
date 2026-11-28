#ifdef KITTY_TYPED_GAME
#include "UIMailbox.h"
#include "UINotice.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../../Constants.h"
#include "../../Data/ItemData.h"
#include "../../Util/UtcDate.h"

#include <algorithm>
#include <climits>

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

        // Changes a label only when its text changed, then fits it to width.
        void relabel(Text& label, std::string& shown, std::string text, int16_t width)
        {
            if (text == shown) return;
            shown = std::move(text);
            label.change_text(shown);
            fit_text(label, width);
        }

        Optional<UIMailbox> window() { return UI::get().get_element<UIMailbox>(); }
    }

    UIMailbox::UIMailbox(const Inventory& in_inventory)
        : UIPanel("Mailbox", {"Received", "Send"}), inventory(in_inventory), bag(in_inventory),
          tabs({ITEM_TAB_LABELS.begin(), ITEM_TAB_LABELS.end()}), recipient(mailbox::MAX_NAME, "Recipient"),
          message(mailbox::MAX_MESSAGE, "Message (optional)"), note(Text::A12M, Text::RIGHT, Text::WHITE),
          item_label(Text::A12M, Text::LEFT, Text::WHITE), cost_label(Text::A12M, Text::LEFT, Text::WHITE),
          empty_label(Text::A11M, Text::CENTER, Text::WHITE)
    {
        buttons[BT_CLAIM] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Claim");
        buttons[BT_RETURN] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Send Back", PanelButton::SECONDARY);
        buttons[BT_DELETE] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Delete", PanelButton::TERTIARY);
        buttons[BT_MESOS] = std::make_unique<PanelButton>(PanelButton::BUTTON, PanelList::mesos(0), PanelButton::SECONDARY);
        buttons[BT_SEND] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Send");
        bag.set_tab(ITEM_TABS[0]);
        update_screen(Constants::viewwidth(), Constants::viewheight());
        refresh();
    }

    void UIMailbox::update()
    {
        UIPanel::update();
        for (auto* field : {&recipient, &message}) field->update(position);
        if (rows_stale && box)
        {
            rows_stale = false;
            std::vector<PanelList::Row> rows;
            for (const auto& parcel : box->parcels)
            {
                auto row = parcel.item_id ? PanelList::item(parcel.item_id, parcel.quantity) : PanelList::Row{};
                if (!parcel.item_id) row.name = "Mesos";
                row.tag = "From " + parcel.sender;
                if (parcel.meso > 0) row.detail = PanelList::mesos(parcel.meso);
                row.note = utc_date(parcel.sent_ms);
                row.description = parcel.message;
                rows.push_back(std::move(row));
            }
            for (const auto& gift : box->gifts)
            {
                auto row = PanelList::item(gift.item_id, gift.quantity);
                row.tag = "Gift from " + gift.from;
                row.note = "In your Cash Shop inventory";
                row.description = gift.message;
                rows.push_back(std::move(row));
            }
            list.set_rows(rows);
        }
        bag.update();
        const auto item = bag.selected();
        relabel(item_label, item_text, item ? "Item: " + ItemData::get(item->id).get_name() +
            (item->count > 1 ? " (" + std::to_string(item->count) + ")" : "") : "Item: none - pick one from your bag",
            item_row.width());
        refresh();
    }

    int64_t UIMailbox::cost() const { return meso_amount + mailbox::fee(meso_amount); }

    const mailbox::Parcel* UIMailbox::selected_parcel() const
    {
        const int index = list.selected();
        return box && index >= 0 && index < static_cast<int>(box->parcels.size()) ? &box->parcels[index] : nullptr;
    }

    // Button states and texts from the mailbox, the draft and the pending command.
    void UIMailbox::refresh()
    {
        const auto button = [this](uint16_t id) -> PanelButton& { return static_cast<PanelButton&>(*buttons.at(id)); };
        const bool parcel = selected_parcel() && !pending;
        for (const uint16_t id : {BT_CLAIM, BT_RETURN, BT_DELETE}) button(id).set_enabled(parcel);
        const int64_t total = cost();
        short_meso = total > inventory.get_meso();
        const bool named = !mailbox::recipient_name(recipient.text()).empty();
        button(BT_SEND).set_enabled(!pending && named && (bag.selected() || meso_amount > 0) && !short_meso);

        relabel(cost_label, cost_text, short_meso ? "Not enough mesos: " + PanelList::mesos(total) + " needed" :
            "Cost: " + PanelList::mesos(total) + " (fee " + PanelList::mesos(total - meso_amount) + ")", cost_row.width());
        relabel(empty_label, empty_text, box ? (box->parcels.empty() && box->gifts.empty() ? "Your mailbox is empty." : "") :
            pending ? "Opening your mailbox..." : "The mailbox could not be opened.", list_area.width());
    }

    void UIMailbox::layout_content()
    {
        const int target = px(TARGET), pad = px(PAD), gap = px(GAP), label = px(LABEL);
        const auto rel = [this](const Rect& screen) { return Rect(screen.getlt() - position, screen.getrb() - position); };
        const auto button = [this](uint16_t id) { return static_cast<PanelButton*>(buttons[id].get()); };
        const bool sending = selected_tab() == SEND;
        for (const uint16_t id : {BT_CLAIM, BT_RETURN, BT_DELETE}) button(id)->set_active(!sending);
        for (const uint16_t id : {BT_MESOS, BT_SEND}) button(id)->set_active(sending);

        if (!sending)
        {
            const auto inner = content();
            PanelButton::place_row({button(BT_CLAIM), button(BT_RETURN), button(BT_DELETE)},
                rel(make_rect(inner.l(), inner.r(), inner.b() - target, inner.b())));
            list_area = make_rect(inner.l(), inner.r(), inner.t(), inner.b() - target - gap);
            list.set_area(list_area);
            for (auto* field : {&recipient, &message}) field->place({}, position);
            tabs_area = item_row = cost_row = {};
        }
        else
        {
            const auto columns = panes({55, 45});
            const auto form = columns[0];
            bag.set_area(columns[1]);
            tabs_area = bag.footer();
            tabs.set_area(tabs_area);
            // Recipient beside the mesos button, the message, the item and cost lines, then Send.
            const auto inner = make_rect(form.l() + pad, form.r() - pad, form.t() + pad, form.b() - pad);
            const auto top = make_rect(inner.l(), inner.r(), inner.t(), inner.t() + target);
            const int left = PanelButton::place_row({button(BT_MESOS)}, rel(top)) + position.x();
            recipient.place(make_rect(inner.l(), left - gap, top.t(), top.b()), position);
            message.place(make_rect(inner.l(), inner.r(), top.b() + gap, top.b() + gap + target), position);
            item_row = make_rect(inner.l(), inner.r(), message.box.b() + gap, message.box.b() + gap + label);
            cost_row = make_rect(inner.l(), inner.r(), item_row.b(), item_row.b() + label);
            PanelButton::place_row({button(BT_SEND)}, rel(make_rect(inner.l(), inner.r(), inner.b() - target, inner.b())));
            list_area = {};
        }
        const auto fit = [](Text& label, const std::string& text, int16_t width) {
            label.change_text(text);
            fit_text(label, width);
        };
        fit(item_label, item_text, item_row.width());
        fit(cost_label, cost_text, cost_row.width());
        fit(empty_label, empty_text, list_area.width());
        fit(note, note_text, header_actions().width());
    }

    void UIMailbox::draw_content(float) const
    {
        if (selected_tab() == RECEIVED)
        {
            list.draw();
            if (!empty_text.empty()) draw_text_in(empty_label, list_area, Text::CENTER, UIStyle::TEXT_MUTED);
        }
        else
        {
            recipient.draw(position);
            message.draw(position);
            draw_text_in(item_label, item_row, Text::LEFT, UIStyle::TEXT);
            draw_text_in(cost_label, cost_row, Text::LEFT, short_meso ? UIStyle::HP : UIStyle::TEXT_MUTED);
            bag.draw(bag.header().r());
            tabs.draw();
        }
        draw_text_in(note, header_actions(), Text::RIGHT, refused ? UIStyle::HP : UIStyle::NAV_TEXT);
    }

    void UIMailbox::tab_changed(size_t)
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        release_focus();
        layout_content();
        refresh();
    }

    UIElement::CursorResult UIMailbox::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        last_cursor = cursorpos;
        const bool sending = selected_tab() == SEND;
        if (sending)
            for (auto* field : {&recipient, &message})
                if (const auto state = field->cursor(down, cursorpos); state != Cursor::IDLE) return {state, true};
        if (sending && tabs_area.contains(cursorpos))
        {
            if (const int segment = tabs.segment_at(cursorpos); down && segment >= 0 &&
                static_cast<size_t>(segment) != tabs.selected())
            {
                tabs.select(segment);
                bag.set_tab(ITEM_TABS[segment]);
                refresh();
            }
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
        }
        if (sending ? bag.grid().cursor(cursorpos, down) : list.cursor(cursorpos, down))
            return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};

        const int hit = sending ? bag.grid().slot_at(cursorpos) : list.row_at(cursorpos);
        if (hit >= 0)
        {
            if (!down)
            {
                const auto parcels = box ? static_cast<int>(box->parcels.size()) : 0;
                const int32_t id = sending ? bag.items()[hit].id : hit < parcels ? box->parcels[hit].item_id :
                    box->gifts[hit - parcels].item_id;
                if (id) UI::get().show_item(Tooltip::SHOP, id);
                else UI::get().clear_tooltip(Tooltip::SHOP);
                return {Cursor::CANCLICK, true};
            }
            if (const uint64_t press = UI::get().get_cursor_press_id(); press != row_press)
            {
                // A second press on the attached item takes it off.
                row_press = press;
                if (sending) bag.grid().select(hit == bag.grid().selected() ? -1 : hit);
                else list.select(hit);
                refresh();
            }
            return {Cursor::CLICKING, true};
        }
        UI::get().clear_tooltip(Tooltip::SHOP);
        return UIPanel::send_window_cursor(down, cursorpos);
    }

    bool UIMailbox::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (selected_tab() == SEND ? bag.grid().cursor(cursorpos, down) : list.cursor(cursorpos, down)) return down;
        return UIPanel::remove_window_cursor(down, cursorpos);
    }

    void UIMailbox::send_scroll(double yoffset)
    {
        if (selected_tab() == RECEIVED) list.scroll_wheel(yoffset);
        else if (bag.area().contains(last_cursor)) bag.grid().scroll_wheel(yoffset);
    }

    Button::State UIMailbox::button_pressed(uint16_t id)
    {
        const auto& pressed = buttons.at(id);
        if (!active || !pressed->is_active() || pressed->get_state() == Button::DISABLED) return Button::NORMAL;
        const auto* parcel = selected_parcel();
        if (!parcel && (id == BT_CLAIM || id == BT_RETURN || id == BT_DELETE)) return Button::NORMAL;
        switch (id)
        {
        case BT_CLAIM:
            sent(mailbox::claim(parcel->id));
            break;
        case BT_RETURN:
            sent(mailbox::send_back(parcel->id));
            break;
        case BT_DELETE:
            UI::get().emplace<UIYesNo>("Delete this package? Its contents will be lost.", [parcel_id = parcel->id](bool yes) {
                if (auto mail = window(); mail && yes) mail->discard(parcel_id);
            }, "Delete", "Cancel", "Mailbox");
            break;
        case BT_MESOS:
            UI::get().emplace<UIEnterNumber>("How many mesos would you like to send?", [](int32_t meso) {
                if (auto mail = window()) mail->set_meso(meso);
            }, 0, static_cast<int32_t>(std::min<int64_t>(inventory.get_meso(), INT32_MAX)), meso_amount, 0, "Set");
            break;
        case BT_SEND:
            submit();
            break;
        default:
            break;
        }
        refresh();
        // A press that disabled its button keeps it disabled.
        return pressed->get_state() == Button::DISABLED ? Button::DISABLED : Button::NORMAL;
    }

    void UIMailbox::submit()
    {
        if (!active || selected_tab() != SEND || buttons.at(BT_SEND)->get_state() == Button::DISABLED) return;
        const auto item = bag.selected();
        if (item && bag.tab() != InventoryType::EQUIP && item->count > 1)
            UI::get().emplace<UIEnterNumber>("How many would you like to send?", [](int32_t quantity) {
                if (auto mail = window()) mail->send_quantity(quantity);
            }, 1, item->count, item->count, item->id, "Send");
        else
            send_item(1);
    }

    void UIMailbox::send_quantity(int32_t quantity)
    {
        if (active && !pending && selected_tab() == SEND && bag.selected()) send_item(quantity);
        refresh();
    }

    void UIMailbox::send_item(int32_t quantity)
    {
        const auto item = bag.selected();
        sent(mailbox::send(recipient.text(), item ? bag.tab() : InventoryType::NONE, item ? item->slot : 0,
            item ? item->id : 0, item ? quantity : 0, meso_amount, message.text()));
        sending = pending != 0;
    }

    void UIMailbox::discard(int32_t parcel_id)
    {
        if (active && !pending) sent(mailbox::discard(parcel_id));
        refresh();
    }

    void UIMailbox::set_meso(int32_t meso)
    {
        meso_amount = std::max(0, meso);
        static_cast<PanelButton&>(*buttons.at(BT_MESOS)).set_label(PanelList::mesos(meso_amount));
        layout_content();
        refresh();
    }

    void UIMailbox::reload()
    {
        if (!pending) sent(mailbox::open());
        refresh();
    }

    void UIMailbox::sent(uint64_t request)
    {
        pending = request;
        set_note(request ? "Please wait..." : "The mailbox is not available right now.", !request);
    }

    void UIMailbox::set_note(std::string text, bool refusal)
    {
        refused = refusal;
        note_text = std::move(text);
        note.change_text(note_text);
        fit_text(note, header_actions().width());
    }

    void UIMailbox::set_box(mailbox::Box shown)
    {
        box = std::move(shown);
        list.select(-1);
        rows_stale = true;
        refresh();
    }

    void UIMailbox::result(uint64_t request, const std::string& text, bool was_refused)
    {
        if (!pending || request != pending) return;
        pending = 0;
        set_note(text, was_refused);
        if (sending && !refused)
        {
            recipient.set_text({});
            message.set_text({});
            bag.grid().select(-1);
            set_meso(0);
        }
        sending = false;
        refresh();
    }

    void UIMailbox::cancel()
    {
        pending = 0;
        sending = false;
        set_note({}, false);
        refresh();
    }

    void UIMailbox::release_focus()
    {
        recipient.release();
        message.release();
    }

    void UIMailbox::toggle_active()
    {
        UIPanel::toggle_active();
        if (!active) release_focus();
    }

    void UIMailbox::close()
    {
        UI::get().clear_tooltip(Tooltip::SHOP);
        release_focus();
        UIPanel::close();
    }
}
#endif
