#pragma once
#include "../Components/BagPane.h"
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include "../../Character/Look/CharLook.h"
#include "../../Net/PlayerShop.h"

#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    // Player shop or hired merchant room for its owner and visitors: the listings, the seated visitors and the room's
    // actions beside the shared Bag pane. The owner lists bag items (per bundle, bundles, price), opens and closes the
    // shop (a merchant before opening: it then runs without its owner); a visitor buys bundles and leaves. An owner back
    // inside its open merchant views the last visitors, closes it or steps out. Everyone in the room can chat. The owner
    // sees its sales log (Sales) and a merchant's time open; seated visitors with a look stand above the listings when
    // the pane is tall enough.
    // player_shop::changed opens, refreshes and hides it; closing it leaves or closes.
    class UIPlayerShop : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::PLAYERSHOP;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        UIPlayerShop(const Inventory& inventory, player_shop::Room room, bool owner);

        void update() override;
        void send_scroll(double yoffset) override;

        bool is_owner() const { return owner; }
        // The owner is back inside its open merchant.
        bool is_tending() const { return tending; }
        // Status line for leaving the room.
        std::string exit_text(kitty_game_v1_PlayerShopExit exit) const;
        void set_room(player_shop::Room room);
        // Leaves without a command: the room is gone.
        void hide();
        // The reply to a command: empty text is accepted, else the refusal. Other requests are ignored.
        void result(uint64_t request, const std::string& text);
        // Quantity dialog answers: the listing draft's next value, and the bundles to buy from a listing.
        void listing_value(int32_t value);
        void buy(size_t index, int32_t item_id, int32_t bundles);

    protected:
        enum Buttons : uint16_t { BT_LIST, BT_OPEN, BT_BUY, BT_EXIT, BT_CHAT, BT_VISITORS, BT_CLOSE, BT_SALES };

        // Sends LeavePlayerShop, or ClosePlayerShop for the owner (leave again when tending), then hides.
        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const player_shop::Room& room() const { return shown; }
        const PanelList& listing_list() const { return listings; }
        BagPane& bag_pane() { return bag; }
        // The status note as drawn: the last command, else the room's state.
        const std::string& status() const { return note_text; }
        uint64_t pending_request() const { return pending; }
        // The band of visitor avatars, empty when none is drawn.
        Rectangle<int16_t> portrait_band() const { return portraits; }

    private:
        // A bag stack being listed; each quantity dialog fills the next step.
        struct Draft
        {
            enum Step { PER_BUNDLE, BUNDLES, PRICE, DONE };
            InventoryItem item{};
            bool equipment = false;
            int32_t per_bundle = 1, bundles = 1;
            Step step = DONE;
        };

        void refresh();
        void load_looks();
        void fit_labels();
        std::string state_text() const;
        void sent(uint64_t request);
        void start_listing();
        // Skips steps with one choice and asks for the next value; dialogs open from update, outside a dialog's answer.
        void prompt_listing();
        void start_buy();

        const Inventory& inventory;
        const bool owner, tending;
        player_shop::Room shown;
        BagPane bag;
        PanelList listings;
        Draft draft;
        // opening: the owner sent Open, so a merchant's exit means it now runs.
        bool rows_stale = true, prompt = false, refused = false, opening = false;
        uint64_t pending = 0, row_press = 0;
        std::string message, heading_text, visitors_text, note_text;
        Text heading, visitors, note, empty_text;
        // Avatars of shown.visitors, in order.
        std::vector<std::optional<CharLook>> looks;
        Rectangle<int16_t> pane, heading_row, visitors_row, portraits;
        Point<int16_t> last_cursor;
    };
}
