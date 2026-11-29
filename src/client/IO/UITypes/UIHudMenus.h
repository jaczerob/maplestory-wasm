#pragma once
#include "../Components/PanelShell.h"

#include <string>

namespace jrc
{
    // Menu drawer at the right: shortcut glyphs and Close on top, a grid of window tiles, and system glyphs below.
    class UIMainMenu : public UIPanel
    {
    public:
        static constexpr Type TYPE = MAINMENU;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        enum Entry : uint16_t
        {
            CHARACTER, INVENTORY, EQUIPMENT, SKILLS, QUESTS, WORLD_MAP, PARTY,
            KEY_CONFIG, QUICK_SLOTS, OPTIONS, CASH_SHOP, TRADE, QUIT, CHANNEL, BUDDIES, GUILD, MESSENGER, MONSTER_BOOK,
            MAILBOX, FAMILY, GM_TOOLS, ENTRY_COUNT
        };

        UIMainMenu();

        void toggle_active() override;

    protected:
        Button::State button_pressed(uint16_t id) override;
        void layout_content() override;
        void draw_frame() const override;
        bool centred_card() const override { return false; }
        // Taps outside the drawer close it.
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        // Screen rectangle of the drawer.
        Rectangle<int16_t> drawer() const { return drawer_area; }
        // Key chip label of a tile: the key bound to its window, on desktop only.
        std::string key_name(uint16_t id) const;

    private:
        void refresh_keys();

        Rectangle<int16_t> drawer_area;
    };
}
