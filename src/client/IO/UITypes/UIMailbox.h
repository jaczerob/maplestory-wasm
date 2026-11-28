#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/BagPane.h"
#include "../Components/PanelControls.h"
#include "../Components/PanelField.h"
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include "../../Net/Mailbox.h"

#include <optional>
#include <string>

namespace jrc
{
    // Duey mailbox. Received: the pending parcels (claim, send back, delete) and the Cash Shop gifts waiting in
    // the Cash Inventory. Send: recipient, message, mesos and one bag item beside the shared Bag pane, with the cost.
    // One mail command is pending at a time; each accepted reply replaces the shown mailbox.
    class UIMailbox : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::MAILBOX;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        enum Tab : size_t { RECEIVED, SEND };

        explicit UIMailbox(const Inventory& inventory);

        void update() override;
        void send_scroll(double yoffset) override;
        void toggle_active() override;

        // Sends OpenMailbox unless a command is pending.
        void reload();
        void set_box(mailbox::Box box);
        // The reply to a command: text is presented in the note, red when refused. Other requests are ignored.
        void result(uint64_t request, const std::string& text, bool refused);
        // Forgets a pending command without a reply, as a new field does.
        void cancel();
        // Dialog answers: the mesos to send, the quantity of the bag item, a confirmed delete.
        void set_meso(int32_t meso);
        void send_quantity(int32_t quantity);
        void discard(int32_t parcel_id);

    protected:
        enum Buttons : uint16_t { BT_CLAIM, BT_RETURN, BT_DELETE, BT_MESOS, BT_SEND };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const std::optional<mailbox::Box>& shown_box() const { return box; }
        const PanelList& mail_list() const { return list; }
        BagPane& bag_pane() { return bag; }
        const SegmentedControl& bag_tabs() const { return tabs; }
        PanelField& recipient_field() { return recipient; }
        PanelField& message_field() { return message; }
        int32_t meso() const { return meso_amount; }
        // The mesos to send plus their fees.
        int64_t cost() const;
        // The note as drawn: the last command's text, else empty.
        const std::string& status() const { return note_text; }
        const std::string& item_line() const { return item_text; }
        const std::string& cost_line() const { return cost_text; }
        const std::string& empty_line() const { return empty_text; }
        uint64_t pending_request() const { return pending; }

    private:
        // The selected row's parcel, or null for a gift or no selection.
        const mailbox::Parcel* selected_parcel() const;
        void refresh();
        void sent(uint64_t request);
        void set_note(std::string text, bool refusal);
        void submit();
        void send_item(int32_t quantity);
        void release_focus();

        const Inventory& inventory;
        std::optional<mailbox::Box> box;
        BagPane bag;
        PanelList list;
        SegmentedControl tabs;
        PanelField recipient, message;
        int32_t meso_amount = 0;
        bool rows_stale = false, refused = false, short_meso = false, sending = false;
        uint64_t pending = 0, row_press = 0;
        std::string note_text, item_text, cost_text, empty_text;
        Text note, item_label, cost_label, empty_label;
        Rectangle<int16_t> tabs_area, item_row, cost_row, list_area;
        Point<int16_t> last_cursor;
    };
}
#endif
