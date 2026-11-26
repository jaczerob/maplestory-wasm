#include "UIHudMenus.h"

#include "UINotice.h"
#include "UIGameOptions.h"
#include "UIQuickSlot.h"
#include "../UI.h"

#include "../../Constants.h"
#include "nlnx/nx.hpp"

#include <algorithm>
#include <array>

namespace jrc
{
    namespace
    {
        struct MenuEntry
        {
            const char* label;
            // NOACTION entries open their window directly.
            KeyAction::Id action;
            const char* icon;
        };

        constexpr std::array<MenuEntry, UIMainMenu::ENTRY_COUNT> ENTRIES{{
            {"Character", KeyAction::CHARSTATS, "UIWindow.img/KeyConfig/icon/2"},
            {"Inventory", KeyAction::INVENTORY, "UIWindow.img/KeyConfig/icon/1"},
            {"Equipment", KeyAction::EQUIPS, "UIWindow.img/KeyConfig/icon/0"},
            {"Skills", KeyAction::SKILLBOOK, "UIWindow.img/KeyConfig/icon/3"},
            {"Quests", KeyAction::QUESTLOG, "UIWindow.img/KeyConfig/icon/8"},
            {"World Map", KeyAction::WORLDMAP, "UIWindow.img/KeyConfig/icon/5"},
            {"Party", KeyAction::PARTY, "UIWindow.img/KeyConfig/icon/19"},
            {"Key Config", KeyAction::KEYCONFIG, "UIWindow.img/KeyConfig/icon/9"},
            {"Quick Slots", KeyAction::NOACTION, "UIWindow.img/KeyConfig/icon/15"},
            {"Options", KeyAction::NOACTION, "StatusBar2.img/mainBar/BtSystem/normal/0"},
            {"Cash Shop", KeyAction::CASHSHOP, "UIWindow.img/KeyConfig/icon/23"},
            {"Trade", KeyAction::MTS, "StatusBar2.img/mainBar/BtMTS/normal/0"},
            {"Quit", KeyAction::NOACTION, "StatusBar2.img/mainBar/System/BtGameQuit/normal/0"}
        }};
    }

    UIMainMenu::UIMainMenu() : UIPanel("Menu")
    {
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
            buttons[id] = std::make_unique<PanelButton>(PanelButton::ROUND, ENTRIES[id].label);
        update_screen(Constants::viewwidth(), Constants::viewheight());
    }

    void UIMainMenu::load_art()
    {
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
            static_cast<PanelButton&>(*buttons.at(id)).set_icon(nl::nx::ui.resolve(ENTRIES[id].icon));
    }

    void UIMainMenu::layout_content()
    {
        const auto area = content();
        const int16_t gap = Constants::ui_pixels(8);
        const int16_t target = Constants::ui_pixels(44);
        const int16_t largest = Constants::ui_pixels(64);
        int16_t cell_width = largest;
        for (const auto& entry : buttons)
            cell_width = std::max<int16_t>(cell_width, static_cast<PanelButton&>(*entry.second).label_width() + gap);

        const int columns = std::max(1, (area.width() + gap) / (cell_width + gap));
        const int rows = (ENTRY_COUNT + columns - 1) / columns;
        // The largest circle that fits every row; overflow rows are hidden if even 44 px does not fit.
        const int fitting = (area.height() + gap) / rows - gap - PanelButton::LABEL_HEIGHT;
        const auto circle = static_cast<int16_t>(std::clamp<int>(fitting, target, largest));
        const auto cell_height = static_cast<int16_t>(circle + PanelButton::LABEL_HEIGHT);
        const int visible_rows = (area.height() + gap) / (cell_height + gap);
        const int16_t left = area.l() - position.x() + (area.width() - columns * cell_width - (columns - 1) * gap) / 2;
        const int16_t top = area.t() - position.y();
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
        {
            auto& button = static_cast<PanelButton&>(*buttons.at(id));
            const int row = id / columns;
            const auto x = static_cast<int16_t>(left + id % columns * (cell_width + gap));
            const auto y = static_cast<int16_t>(top + row * (cell_height + gap));
            button.set_active(row < visible_rows);
            button.set_area({x, static_cast<int16_t>(x + cell_width), y, static_cast<int16_t>(y + cell_height)});
        }
    }

    Button::State UIMainMenu::button_pressed(uint16_t id)
    {
        if (id >= ENTRY_COUNT) return Button::NORMAL;
        close();
        switch (id)
        {
        case QUICK_SLOTS:
            UI::get().emplace<UIQuickSlot>(UI::get().get_keyboard());
            break;
        case OPTIONS:
            UI::get().emplace<UIGameOptions>();
            break;
        case QUIT:
            UI::get().emplace<UIYesNo>("Quit game?", [](bool yes)
            {
                if (yes)
                    UI::get().quit();
            });
            break;
        default:
            UI::get().send_menu(ENTRIES[id].action);
            break;
        }
        return Button::NORMAL;
    }
}
