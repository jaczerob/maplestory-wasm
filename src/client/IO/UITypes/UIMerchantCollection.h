#pragma once
#ifdef KITTY_TYPED_GAME
#include "../Components/PanelList.h"
#include "../Components/PanelShell.h"

#include "../../Net/PlayerShop.h"

#include <string>

namespace jrc
{
    // Fredrick's escrow from a closed hired merchant: its earnings and unsold stacks, all taken at once with Collect.
    // player_shop::collection_opened opens it; closing it sends nothing.
    class UIMerchantCollection : public UIPanel
    {
    public:
        static constexpr Type TYPE = UIElement::MERCHANTCOLLECTION;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        explicit UIMerchantCollection(player_shop::Collection collection);

        void update() override;
        void send_scroll(double yoffset) override;
        // The reply to Collect, also after Close: empty text is accepted and hides the window, else the refusal shows.
        void result(uint64_t request, const std::string& text);
        // Closes and forgets the pending claim: the field is gone.
        void hide();

    protected:
        enum Buttons : uint16_t { BT_COLLECT };

        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

        const PanelList& item_list() const { return items; }
        // The status note as drawn: the last claim, else what there is to collect.
        const std::string& status() const { return note_text; }
        uint64_t pending_request() const { return pending; }

    private:
        bool empty() const { return shown.meso == 0 && shown.items.empty(); }
        void refresh();
        void fit_labels();

        player_shop::Collection shown;
        PanelList items;
        bool rows_stale = true, refused = false;
        uint64_t pending = 0;
        std::string message, note_text;
        Text earnings, note, empty_text;
        Rectangle<int16_t> earnings_row, pane;
        Point<int16_t> last_cursor;
    };
}
#endif
