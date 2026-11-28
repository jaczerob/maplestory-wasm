#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/BagPane.h"
#include "../Components/PanelShell.h"
#include "../Components/SlotGrid.h"

#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    // Trade window: the partner's and the owner's offers (stacks, mesos, confirmation) above Confirm and
    // Cancel, beside the shared Bag pane with Mesos and Offer. The offers come from game::SocialState;
    // trade::sync opens and hides the window. Closing it cancels the trade.
    class UITrade : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::TRADE;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        // One side of the window: who, what and whether it is locked.
        struct Offer
        {
            std::string name;
            int32_t meso = 0;
            bool confirmed = false;
            // Item ID and quantity, in offer order.
            std::vector<std::pair<int32_t, int32_t>> items;
        };

        explicit UITrade(const Inventory& inventory);

        void update() override;
        void send_scroll(double yoffset) override;

        // Leaves without a command: the room is gone.
        void hide();
        // The reply to a command: empty text is accepted, else the refusal. Other requests are ignored.
        void result(uint64_t request, const std::string& text);
        // A TradeNotice outcome replaces the status note.
        void notice(const std::string& text);
        // Sends an amount from the mesos dialog.
        void offer_meso(int32_t amount);

    protected:
        enum Buttons : uint16_t { BT_OFFER, BT_MESOS, BT_CONFIRM, BT_CANCEL };

        // Sends CancelTrade while a room is open, then hides.
        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const Offer& own_offer() const { return sides[OWN].offer; }
        const Offer& partner_offer() const { return sides[PARTNER].offer; }
        const SlotGrid& offer_grid(bool own) const { return sides[own ? OWN : PARTNER].grid; }
        const BagPane& bag_pane() const { return bag; }
        BagPane& bag_pane() { return bag; }
        // The status note as drawn: the last command or notice, else the trade's state.
        const std::string& status() const { return note_text; }
        uint64_t pending_request() const { return pending; }

    private:
        enum Side : size_t { PARTNER, OWN };

        struct View
        {
            Offer offer;
            SlotGrid grid;
            Text label, mesos;
            Rectangle<int16_t> area, header;
        };

        void sync();
        void refresh();
        std::string state_text() const;
        void show_note(const std::string& text);
        void sent(uint64_t request);
        bool locked() const;

        const Inventory& inventory;
        BagPane bag;
        View sides[2];
        int32_t partner_id = 0;
        bool room = false, icons_stale = true, refused = false;
        uint64_t seen = 0, pending = 0, row_press = 0;
        std::string message, note_text;
        Text note, empty_text;
        Rectangle<int16_t> offers;
        Point<int16_t> last_cursor;
    };
}
#endif
