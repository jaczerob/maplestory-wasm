#include "UIHudMenus.h"

#include "UINotice.h"
#include "UIGameOptions.h"
#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../Components/UnifiedHudLayout.h"

#include "../../Constants.h"
#include "../../Configuration.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t PANEL_WIDTH = 79;
        constexpr int16_t TOP_HEIGHT = 34;
        constexpr int16_t BOTTOM_HEIGHT = 41;
        constexpr int16_t BUTTON_HEIGHT = 25;
        constexpr int16_t MAIN_BUTTONS = 7;
        constexpr int16_t SYSTEM_BUTTONS = 3;
        constexpr int16_t main_height = MAIN_BUTTONS * BUTTON_HEIGHT + 24;
        constexpr int16_t system_height = std::max<int16_t>(
            TOP_HEIGHT + BOTTOM_HEIGHT, SYSTEM_BUTTONS * BUTTON_HEIGHT + 24);

        void draw_background(const Texture& top, const Texture& tile, const Texture& bottom,
            Point<int16_t> position, int16_t height)
        {
            top.draw(DrawArgument(position, 1.0f));
            const int16_t tile_height = std::max<int16_t>(0, height - TOP_HEIGHT - BOTTOM_HEIGHT);
            if (tile_height > 0)
                tile.draw(DrawArgument(position + Point<int16_t>(0, TOP_HEIGHT), Point<int16_t>(0, tile_height)));
            bottom.draw(DrawArgument(position + Point<int16_t>(0, height - BOTTOM_HEIGHT), 1.0f));
        }

        void draw_stretched_background(const Texture& top, const Texture& tile, const Texture& bottom,
            Rectangle<int16_t> bounds)
        {
            const auto top_height = std::min<int16_t>(TOP_HEIGHT, bounds.height() / 2);
            const auto bottom_height = std::min<int16_t>(BOTTOM_HEIGHT, bounds.height() - top_height);
            const auto tile_height = static_cast<int16_t>(bounds.height() - top_height - bottom_height);
            const auto draw_part = [&](const Texture& texture, int16_t y, int16_t height) {
                if (height <= 0 || bounds.width() <= 0) return;
                texture.draw(DrawArgument(Point<int16_t>(bounds.l(), y) + texture.get_origin(),
                    {bounds.width(), height}).with_clip(bounds));
            };
            draw_part(top, bounds.t(), top_height);
            draw_part(tile, static_cast<int16_t>(bounds.t() + top_height), tile_height);
            draw_part(bottom, static_cast<int16_t>(bounds.b() - bottom_height), bottom_height);
        }

        // Touch drawer on the right of the panel area, below the HUD icon row.
        Rectangle<int16_t> drawer_bounds()
        {
            const auto layout = UnifiedHudLayout::current();
            const auto& panel = layout.panel;
            const auto width = std::min<int16_t>(panel.width(), Constants::ui_pixels(240));
            const auto top = std::clamp<int16_t>(layout.icon_buttons[UnifiedHudLayout::MENU].b() + Constants::ui_pixels(8),
                panel.t(), panel.b());
            return {static_cast<int16_t>(panel.r() - width), panel.r(), top, panel.b()};
        }

        void place_button(Button& button, Point<int16_t> offset, Point<int16_t> size)
        {
            static_cast<MapleButton&>(button).set_size(size);
            button.set_position({});
            button.set_position(offset - button.bounds({}).getlt());
        }

        Point<int16_t> popup_position(Point<int16_t> anchor, int16_t height)
        {
            const auto usable = Constants::usable_ui();
            if (anchor.x() == 0 && anchor.y() == 0)
            {
                const int bottom = std::min<int>(Constants::viewheight(), usable.b() + Constants::VIEWYOFFSET);
                anchor = { static_cast<int16_t>((usable.l() + usable.r()) / 2),
                    static_cast<int16_t>(bottom - 46) };
            }

            return {
                static_cast<int16_t>(std::clamp<int>(anchor.x() - PANEL_WIDTH / 2, usable.l(),
                    std::max<int>(usable.l(), usable.r() - PANEL_WIDTH))),
                static_cast<int16_t>(std::clamp<int>(anchor.y() - 22 - height, usable.t(),
                    std::max<int>(usable.t(), usable.b() - height)))
            };
        }
    }

    UIMainMenu::UIMainMenu(Point<int16_t> popup_anchor) : UIWindow({1, 0}),
        anchor(popup_anchor), screen_width(Constants::viewwidth()),
        screen_height(Constants::viewheight()), centered_anchor(popup_anchor == Point<int16_t>())
    {
        nl::node src = nl::nx::ui["StatusBar2.img"]["mainBar"]["Menu"];
        background_top = Texture(src["backgrnd"]["0"]);
        background_tile = Texture(src["backgrnd"]["1"]);
        background_bottom = Texture(src["backgrnd"]["2"]);

        buttons[EQUIPS] = std::make_unique<MapleButton>(src["BtEquip"], 8, 8);
        buttons[ITEMS] = std::make_unique<MapleButton>(src["BtItem"], 8, 8 + BUTTON_HEIGHT);
        buttons[QUESTS] = std::make_unique<MapleButton>(src["BtQuest"], 8, 8 + 2 * BUTTON_HEIGHT);
        buttons[SKILLS] = std::make_unique<MapleButton>(src["BtSkill"], 8, 8 + 3 * BUTTON_HEIGHT);
        buttons[STATS] = std::make_unique<MapleButton>(src["BtStat"], 8, 8 + 4 * BUTTON_HEIGHT);
        const auto mainbar = nl::nx::ui["StatusBar2.img"]["mainBar"];
        buttons[CASHSHOP] = std::make_unique<MapleButton>(mainbar["BtCashShop"]);
        buttons[TRADE] = std::make_unique<MapleButton>(mainbar["BtMTS"]);
        buttons[SYSTEM] = std::make_unique<MapleButton>(mainbar["BtSystem"]);

        update_screen(screen_width, screen_height);
    }

    void UIMainMenu::update_screen(int16_t width, int16_t height)
    {
        if (!centered_anchor)
            anchor += Point<int16_t>(static_cast<int16_t>(width - screen_width),
                static_cast<int16_t>(height - screen_height));
        screen_width = width;
        screen_height = height;

        if (Constants::touch_first())
        {
            touch_layout = true;
            const auto bounds = drawer_bounds();
            position = bounds.getlt();
            dimension = bounds.getrb() - bounds.getlt();
            const int16_t padding = Constants::ui_pixels(6);
            const int16_t target = Constants::ui_pixels(44);
            columns = dimension.x() >= 2 * target + 3 * padding ? 2 : 1;
            const int16_t rows = (BUTTON_COUNT + columns - 1) / columns;
            visible_rows = std::clamp<int>((dimension.y() - padding) / (target + padding), 0, rows);
            first_row = std::clamp<int16_t>(first_row, 0, rows - visible_rows);
            if (visible_rows > 0 && visible_rows < rows)
                drawer_slider = Slider(0, {padding, static_cast<int16_t>(dimension.y() - padding)},
                    static_cast<int16_t>(dimension.x() - 13), visible_rows, rows,
                    [this, rows](bool upwards) {
                        first_row = std::clamp<int16_t>(first_row + (upwards ? -1 : 1), 0, rows - visible_rows);
                        drawer_slider.setrows(first_row, visible_rows, rows);
                        place_drawer_buttons();
                    });
            else
                drawer_slider.setenabled(false);
            if (drawer_slider.isenabled()) drawer_slider.setrows(first_row, visible_rows, rows);
            place_drawer_buttons();
            return;
        }

        if (touch_layout)
            for (uint16_t id = EQUIPS; id <= STATS; ++id)
            {
                auto& button = *buttons.at(id);
                static_cast<MapleButton&>(button).set_size({});
                button.set_position({8, static_cast<int16_t>(8 + id * BUTTON_HEIGHT)});
                button.set_active(true);
            }
        touch_layout = false;
        buttons.at(CASHSHOP)->set_active(false);
        // Trade and System lost their dock buttons; list them below the panel buttons.
        for (auto id : {TRADE, SYSTEM})
        {
            auto& button = *buttons.at(id);
            place_button(button, {8, static_cast<int16_t>(8 + (id - 1) * BUTTON_HEIGHT)},
                {PANEL_WIDTH - 16, BUTTON_HEIGHT - 3});
            button.set_active(true);
        }
        dimension = {PANEL_WIDTH, main_height};
        set_default_position(popup_position(anchor, main_height));
    }

    void UIMainMenu::place_drawer_buttons()
    {
        const int16_t padding = Constants::ui_pixels(6);
        const int16_t target = Constants::ui_pixels(44);
        const int16_t scrollbar = drawer_slider.isenabled() ? 16 : 0;
        const int16_t button_width = (dimension.x() - scrollbar - (columns + 1) * padding) / columns;
        for (uint16_t id = EQUIPS; id < BUTTON_COUNT; ++id)
        {
            auto& button = *buttons.at(id);
            const int row = id / columns - first_row;
            const bool visible = button_width > 0 && row >= 0 && row < visible_rows;
            button.set_active(visible);
            if (visible)
                place_button(button, {static_cast<int16_t>(padding + (id % columns) * (button_width + padding)),
                    static_cast<int16_t>(padding + row * (target + padding))}, {button_width, target});
        }
    }

    Button::State UIMainMenu::button_pressed(uint16_t id)
    {
        active = false;
        switch (id)
        {
        case EQUIPS: UI::get().send_menu(KeyAction::EQUIPS); break;
        case ITEMS: UI::get().send_menu(KeyAction::INVENTORY); break;
        case QUESTS: UI::get().send_menu(KeyAction::QUESTLOG); break;
        case SKILLS: UI::get().send_menu(KeyAction::SKILLBOOK); break;
        case STATS: UI::get().send_menu(KeyAction::CHARSTATS); break;
        case CASHSHOP: UI::get().send_menu(KeyAction::CASHSHOP); break;
        case TRADE: UI::get().send_menu(KeyAction::MTS); break;
        case SYSTEM: UI::get().emplace<UISystemMenu>(); break;
        default: break;
        }

        return Button::NORMAL;
    }

    void UIMainMenu::draw(float) const
    {
        if (touch_layout)
        {
            draw_stretched_background(background_top, background_tile, background_bottom, get_bounds());
            if (drawer_slider.isenabled()) drawer_slider.draw(position);
        }
        else
            draw_background(background_top, background_tile, background_bottom, position, dimension.y());
        UIWindow::draw(1.0f);
    }

    UIElement::CursorResult UIMainMenu::send_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        if (touch_layout && drawer_slider.isenabled())
        {
            const auto state = drawer_slider.send_cursor(cursorpos - position, down);
            if (state != Cursor::IDLE) return {state, true};
        }
        return UIWindow::send_window_cursor(down, cursorpos);
    }

    bool UIMainMenu::remove_window_cursor(bool down, Point<int16_t> cursorpos)
    {
        return (touch_layout && drawer_slider.remove_cursor(down)) ||
            UIWindow::remove_window_cursor(down, cursorpos);
    }

    void UIMainMenu::send_scroll(double yoffset)
    {
        if (touch_layout && drawer_slider.isenabled()) drawer_slider.send_scroll(yoffset);
    }

    void UIMainMenu::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape)
            active = false;
    }

    UISystemMenu::UISystemMenu(Point<int16_t> popup_anchor) : UIWindow({1, 0}),
        anchor(popup_anchor), screen_width(Constants::viewwidth()),
        screen_height(Constants::viewheight()), centered_anchor(popup_anchor == Point<int16_t>())
    {
        nl::node src = nl::nx::ui["StatusBar2.img"]["mainBar"]["System"];
        background_top = Texture(src["backgrnd"]["0"]);
        background_tile = Texture(src["backgrnd"]["1"]);
        background_bottom = Texture(src["backgrnd"]["2"]);

        buttons[KEYSETTING] = std::make_unique<MapleButton>(src["BtKeySetting"], 8, 8);
        buttons[QUIT] = std::make_unique<MapleButton>(src["BtGameQuit"], 8, 8 + BUTTON_HEIGHT);
        buttons[HPSETTING] = std::make_unique<MapleButton>(src["BtGameOption"], 8, 8 + 2 * BUTTON_HEIGHT);

        update_screen(screen_width, screen_height);
    }

    void UISystemMenu::update_screen(int16_t width, int16_t height)
    {
        if (!centered_anchor)
            anchor += Point<int16_t>(static_cast<int16_t>(width - screen_width),
                static_cast<int16_t>(height - screen_height));
        screen_width = width;
        screen_height = height;
        if (Constants::touch_first())
        {
            touch_layout = true;
            const auto drawer = drawer_bounds();
            const int16_t pad = Constants::ui_pixels(6);
            const int16_t target = Constants::ui_pixels(44);
            const int16_t panel_width = std::min<int16_t>(drawer.width(), Constants::ui_pixels(130));
            const int16_t row_height = std::clamp<int>((drawer.height() - 4 * pad) / SYSTEM_BUTTONS, 0, target);
            position = {static_cast<int16_t>(drawer.r() - panel_width), drawer.t()};
            dimension = drawer.empty() ? Point<int16_t>() :
                Point<int16_t>(panel_width, static_cast<int16_t>(SYSTEM_BUTTONS * row_height + 4 * pad));
            for (uint16_t id = KEYSETTING; id <= HPSETTING; ++id)
            {
                auto& button = *buttons.at(id);
                button.set_active(row_height > 0 && panel_width > 2 * pad);
                if (button.is_active())
                    place_button(button, {pad, static_cast<int16_t>(pad + id * (row_height + pad))},
                        {static_cast<int16_t>(panel_width - 2 * pad), row_height});
            }
            return;
        }

        if (touch_layout)
            for (uint16_t id = KEYSETTING; id <= HPSETTING; ++id)
            {
                auto& button = *buttons.at(id);
                static_cast<MapleButton&>(button).set_size({});
                button.set_position({8, static_cast<int16_t>(8 + id * BUTTON_HEIGHT)});
                button.set_active(true);
            }
        touch_layout = false;
        dimension = {PANEL_WIDTH, system_height};
        set_default_position(popup_position(anchor, system_height));
    }

    Button::State UISystemMenu::button_pressed(uint16_t id)
    {
        switch (id)
        {
        case KEYSETTING:
            UI::get().send_menu(KeyAction::KEYCONFIG);
            break;
        case QUIT:
            UI::get().emplace<UIYesNo>("Quit game?", [](bool yes)
            {
                if (yes)
                    UI::get().quit();
            });
            break;
        case HPSETTING:
            UI::get().emplace<UIGameOptions>();
            break;
        default:
            break;
        }

        active = false;
        return Button::NORMAL;
    }

    void UISystemMenu::draw(float) const
    {
        if (touch_layout)
            draw_stretched_background(background_top, background_tile, background_bottom, get_bounds());
        else
            draw_background(background_top, background_tile, background_bottom, position, dimension.y());
        UIWindow::draw(1.0f);
    }

    void UISystemMenu::send_key(int32_t, bool pressed, bool escape)
    {
        if (pressed && escape)
            active = false;
    }
}
