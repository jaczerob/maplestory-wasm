#pragma once

#include "../UIElement.h"
#include "../Components/BagPane.h"
#include "../Components/PanelControls.h"
#include "../../Graphics/Text.h"
#include "../../Graphics/Texture.h"
#include "../../Net/Handlers/Helpers/MTSParser.h"

#include <array>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    // Maple Trading System: listing pages by category, the owner's transfers and unsold sales. The typed build
    // adds Buy, Claim and Cancel on the selected row, a seller search, the v83 Cart (add from Browse, buy or
    // remove in Cart), and a Sell view listing a bag stack. One listing action is pending at a time. Controls
    // sit in the classic artwork's right panel, its currency fields and its EXIT button.
    class UIMTS : public UIElement
    {
    public:
        static constexpr Type TYPE = CASHSHOP;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        enum View : uint8_t { BROWSE, TRANSFERS, SALES, CART, SELL };

        explicit UIMTS(const Inventory& inventory);
        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t key, bool pressed, bool escape) override;
        CursorResult send_cursor(bool down, Point<int16_t> pos) override;
        bool remove_cursor(bool down, Point<int16_t> pos) override;
        void send_scroll(double yoffset) override;
        void set_page(MTSPage page);
        void set_transfers(std::vector<MTSListing> listings);
        void set_sales(std::vector<MTSListing> listings);
        void set_cart(std::vector<MTSListing> listings);
        void set_wallet(int32_t nx, int32_t maple_points);
        // The reply to a request: the pending action ends, an accepted listing marks its slot, a refusal shows red.
        void result(uint64_t request, const std::string& text, bool refused);

    protected:
        enum ButtonId : uint16_t { EXIT = 1, PREVIOUS, NEXT, ACTION, SELLER, CART_ACTION, VIEW_FIRST = 10,
            CATEGORY_FIRST = 20, ROW_FIRST = 40 };

        Button::State button_pressed(uint16_t id) override;

        uint8_t view() const { return active_view; }
        int selected_row() const { return selected; }
        uint64_t pending_request() const { return pending; }
        const std::string& seller_filter() const { return seller; }
        // The line above the actions: the selection, its cost, or why the action is unavailable.
        const Text& selection() const { return selection_line; }
        BagPane& bag_pane() { return bag; }
        const SegmentedControl& bag_tabs() const { return tabs; }

    private:
        // A listing row: its icon and the item, seller, price and fee columns.
        struct Row
        {
            Texture icon;
            std::array<Text, 4> cells;
        };

        void request_page();
        void rebuild_rows();
        void update_page_controls();
        void refresh_action();
        void show_view(uint8_t view);
        void place_action();
        const std::vector<MTSListing>& active_listings() const;
        const MTSListing* selected_listing() const;
        // The selected bag stack's sell problem, or empty when it can be listed.
        std::string sell_problem() const;
        void act();
        // Adds the selected Browse listing to the cart, or removes the selected Cart listing.
        void toggle_cart();
        // Whether a Browse listing can go in the cart: another seller's and not in it yet.
        bool cartable(const MTSListing& listing) const;
        void search_seller();
        bool sent(uint64_t request);

        const Inventory& inventory;
        Texture background, list;
        std::array<Row, 16> rows;
        std::array<Text, 6> categories;
        std::array<Text, 5> views;
        Text page_label;
        // NX Prepaid, Maple Points and mesos, in the artwork's three currency fields.
        std::array<Text, 3> balances;
        Text status;
        Text selection_line;
        Text seller_label;
        MTSPage current_page;
        int16_t local_page = 0;
        uint8_t active_view = BROWSE;
        int selected = -1;
        std::vector<MTSListing> transfers;
        std::vector<MTSListing> sales;
        std::vector<MTSListing> cart;
        int32_t nx = 0;
        BagPane bag;
        SegmentedControl tabs;
        uint64_t pending = 0, slot_press = 0;
        std::string seller, refusal;
        // Bag stacks listed this visit; the bag shows them until the return snapshot.
        std::set<std::pair<InventoryType::Id, int16_t>> listed;
        std::pair<InventoryType::Id, int16_t> listing{InventoryType::NONE, 0};
    };
}
