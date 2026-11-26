#pragma once
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"
#include "../Components/SlotGrid.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Character/Look/CharLook.h"
#include "../../Graphics/Text.h"

#include <array>
#include <vector>

namespace jrc
{
    // NPC shop: merchant cards with Buy beside the Bag's tabs and slot grid with Sell and Recharge.
    class UIShop : public UIPanel
    {
    public:
        static constexpr Type TYPE = SHOP;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = true;

        UIShop(const CharLook& charlook, const Inventory& inventory);

        void update() override;
        void send_scroll(double yoffset) override;
        void rightclick(Point<int16_t> cursorpos) override;

        // Packet handlers: these open and fill the shop without reading NX data.
        void reset(int32_t npcid);
        void add_item(int32_t id, int32_t price,
            int32_t pitch, int32_t time, int16_t buyable);
        void add_rechargable(int32_t id, int32_t price, int32_t pitch,
            int32_t time, int16_t chargeprice, int16_t buyable);

        void modify(InventoryType::Id type);
#ifdef JOURNEY_HEADLESS_BOT
        std::vector<int32_t> bot_stock() const;
        bool bot_buy(int32_t id);
        bool bot_sell(int32_t id);
#endif

    protected:
        // One Buy button per visible merchant card, from BUY0; they are added as the visible rows grow.
        enum Buttons : uint16_t { SELL, RECHARGE, TAB0, BUY0 = TAB0 + 5 };

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t buttonid) override;
        CursorResult send_window_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        InventoryType::Id sell_tab() const { return tab; }
        void change_tab(InventoryType::Id tab);
        // Merchant pane, Bag pane.
        const std::array<Rectangle<int16_t>, 2>& shop_panes() const { return views; }
        PanelList merchant;
        SlotGrid owned;

    private:
        struct Offer
        {
            int32_t id;
            int32_t price;
            int16_t buyable;
        };

        void buy() const;
        void sell() const;
        void recharge() const;
        bool can_recharge() const;
        void refresh_actions();
        // Places Buy on the visible merchant cards.
        void place_buy_buttons();
        bool is_buy(uint16_t id) const { return id >= BUY0; }
        void show_item(int index, bool merchant_side);
        void clear_tooltip();

        const Inventory& inventory;
        std::vector<Offer> offers;
        std::vector<InventoryItem> items;
        InventoryType::Id tab = InventoryType::EQUIP;
        Text mesolabel;
        std::array<Rectangle<int16_t>, 2> views;
        Point<int16_t> last_cursor;
        uint64_t row_press = 0;
        bool stale = true;
    };
}
