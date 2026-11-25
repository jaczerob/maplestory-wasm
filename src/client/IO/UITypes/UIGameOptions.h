#pragma once

#include "../UIWindow.h"
#include "../HudStyle.h"
#include "../../Configuration.h"
#include "../../Graphics/Texture.h"

namespace jrc
{
    class UIGameOptions : public UIWindow
    {
    public:
        static constexpr Type TYPE = GAMEOPTIONS;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        UIGameOptions();
        ~UIGameOptions() override;
        void draw(float alpha) const override;
        void update_screen(int16_t width, int16_t height) override;
        void send_key(int32_t key, bool pressed, bool escape) override;
        void received();

    protected:
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursor) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursor) override;

    private:
        void change_percent(int row, int value);
        void apply_draft();
        void cancel();
        void draw_hud_selector() const;
        GameSettings draft;
        GameSettings baseline;
        std::array<Texture, 3> background;
        Texture thumb;
        Texture check;
        std::array<std::array<Texture, 3>, 3> hud_frame;
        HudStyle draft_hud = hud_style();
        bool hud_open = false;
        bool hud_hover = false;
        int hud_choice = 0;
        int selected = 0;
        int dragging_slider = -1;
        uint64_t last_press = 0;
        bool loaded = false;
        bool committed = false;
        enum Buttons : uint16_t { OK, CANCEL };
    };
}
