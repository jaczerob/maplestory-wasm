#pragma once
#include "../Components/PanelShell.h"

namespace jrc
{
    // Menu panel: a grid of round buttons for every window and system action.
    class UIMainMenu : public UIPanel
    {
    public:
        static constexpr Type TYPE = MAINMENU;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        enum Entry : uint16_t
        {
            CHARACTER, INVENTORY, EQUIPMENT, SKILLS, QUESTS, WORLD_MAP, PARTY,
            KEY_CONFIG, QUICK_SLOTS, OPTIONS, CASH_SHOP, TRADE, QUIT, ENTRY_COUNT
        };

        UIMainMenu();

    protected:
        Button::State button_pressed(uint16_t id) override;
        void load_art() override;
        void layout_content() override;
    };
}
