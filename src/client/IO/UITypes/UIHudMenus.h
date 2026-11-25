#pragma once
#include "../UIWindow.h"
#include "../Components/Slider.h"

#include "../../Graphics/Texture.h"

namespace jrc
{
    class UIMainMenu : public UIWindow
    {
    public:
        static constexpr Type TYPE = MAINMENU;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        explicit UIMainMenu(Point<int16_t> anchor = {});
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void send_scroll(double yoffset) override;
        void draw(float alpha) const override;

    protected:
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursorpos) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursorpos) override;

    private:
        enum Buttons : uint16_t { EQUIPS, ITEMS, QUESTS, SKILLS, STATS, CASHSHOP, TRADE, SYSTEM, BUTTON_COUNT };
        void place_drawer_buttons();

        Texture background_top;
        Texture background_tile;
        Texture background_bottom;
        Point<int16_t> anchor;
        int16_t screen_width;
        int16_t screen_height;
        bool centered_anchor;
        bool touch_layout = false;
        int16_t first_row = 0;
        int16_t visible_rows = 0;
        int16_t columns = 1;
        Slider drawer_slider;
    };

    class UISystemMenu : public UIWindow
    {
    public:
        static constexpr Type TYPE = SYSTEMMENU;
        static constexpr bool FOCUSED = false;
        static constexpr bool TOGGLED = true;

        explicit UISystemMenu(Point<int16_t> anchor = {});
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t keycode, bool pressed, bool escape) override;
        void draw(float alpha) const override;

    protected:
        Button::State button_pressed(uint16_t id) override;

    private:
        enum Buttons : uint16_t { KEYSETTING, QUIT, HPSETTING };
        Texture background_top;
        Texture background_tile;
        Texture background_bottom;
        Point<int16_t> anchor;
        int16_t screen_width;
        int16_t screen_height;
        bool centered_anchor;
        bool touch_layout = false;
    };
}
