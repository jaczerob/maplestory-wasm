#include "UIHudMenus.h"

#include "UINotice.h"
#include "UIGameOptions.h"
#include "UIQuickSlot.h"
#include "../UI.h"

#include "../Components/UIIcons.h"
#include "../../Constants.h"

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
            UIIcons::Glyph glyph;
        };

        constexpr std::array<MenuEntry, UIMainMenu::ENTRY_COUNT> ENTRIES{{
            {"Character", KeyAction::CHARSTATS, UIIcons::Glyph::CHARACTER},
            {"Inventory", KeyAction::INVENTORY, UIIcons::Glyph::INVENTORY},
            {"Equipment", KeyAction::EQUIPS, UIIcons::Glyph::EQUIPMENT},
            {"Skills", KeyAction::SKILLBOOK, UIIcons::Glyph::SKILLS},
            {"Quests", KeyAction::QUESTLOG, UIIcons::Glyph::QUESTS},
            {"World Map", KeyAction::WORLDMAP, UIIcons::Glyph::WORLD_MAP},
            {"Party", KeyAction::PARTY, UIIcons::Glyph::PARTY},
            {"Key Config", KeyAction::KEYCONFIG, UIIcons::Glyph::KEY_CONFIG},
            {"Quick Slots", KeyAction::NOACTION, UIIcons::Glyph::QUICK_SLOTS},
            {"Options", KeyAction::NOACTION, UIIcons::Glyph::OPTIONS},
            {"Cash Shop", KeyAction::CASHSHOP, UIIcons::Glyph::CASH_SHOP},
            {"Trade", KeyAction::MTS, UIIcons::Glyph::TRADE},
            {"Quit", KeyAction::NOACTION, UIIcons::Glyph::QUIT}
        }};

        // Round menu cell with a code-drawn glyph in its circle.
        class MenuButton : public PanelButton
        {
        public:
            MenuButton(const MenuEntry& entry) : PanelButton(ROUND, entry.label), glyph(entry.glyph) {}

            void draw(Point<int16_t> parentpos) const override
            {
                PanelButton::draw(parentpos);
                if (!active) return;
                const auto box = bounds(parentpos);
                const auto size = static_cast<int16_t>(std::min<int>(box.width(), box.height() - LABEL_HEIGHT));
                const auto left = static_cast<int16_t>(box.l() + (box.width() - size) / 2);
                UIIcons::draw_glyph(glyph, {left, static_cast<int16_t>(left + size), box.t(),
                    static_cast<int16_t>(box.t() + size)});
            }

        private:
            UIIcons::Glyph glyph;
        };
    }

    UIMainMenu::UIMainMenu() : UIPanel("Menu")
    {
        for (uint16_t id = 0; id < ENTRY_COUNT; ++id)
            buttons[id] = std::make_unique<MenuButton>(ENTRIES[id]);
        update_screen(Constants::viewwidth(), Constants::viewheight());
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
