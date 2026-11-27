#pragma once
#include "../UIElement.h"

#include "../../Graphics/Text.h"

#include <functional>
#include <vector>

namespace jrc
{
    // HUD party button: a PARTY circle with a people glyph that opens a column of HUD_FILL buttons to its left.
    class UIPartyButton : public UIElement
    {
    public:
        static constexpr Type TYPE = PARTYBUTTON;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = false;

        enum Item { CREATE, PARTY, INVITE, LEAVE, NUM_ITEMS };

        // Create when solo; Party, Invite, and Leave in a party.
        static std::vector<Item> items(bool in_party);

        // in_party reports whether the player is in a party.
        explicit UIPartyButton(std::function<bool()> in_party);

        void draw(float alpha) const override;
        void update() override;
        void update_screen(int16_t width, int16_t height) override;
        bool is_in_range(Point<int16_t> cursorpos) const override;
        CursorResult send_cursor(bool pressed, Point<int16_t> cursorpos) override;
        bool remove_cursor(bool clicked, Point<int16_t> cursorpos) override;
        UIElement::Type get_type() const override;

        bool is_menu_open() const { return open; }
        // Hit box of the index-th menu button; empty past the column.
        Rectangle<int16_t> item_bounds(size_t index) const;

    private:
        void update_layout();
        void choose(Item item);
        int item_at(Point<int16_t> cursorpos) const;

        std::function<bool()> in_party;
        Rectangle<int16_t> button;
        Rectangle<int16_t> circle;
        Rectangle<int16_t> menu;
        std::vector<Text> labels;
        bool open = false;
        bool hovered = false;
        int hover_item = -1;
        uint64_t last_press = 0;
    };
}
