#pragma once

#include "../UIWindow.h"
#include "../../Configuration.h"
#include "../../Graphics/Text.h"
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
        void draw(float alpha) const override;
        void send_key(int32_t key, bool pressed, bool escape) override;
        void received(bool success, bool saved);

    protected:
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursor) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursor) override;

    private:
        void describe();
        void change_percent(int row, int value);
        GameSettings draft;
        std::array<Texture, 3> background;
        Texture thumb;
        Texture check;
        Text status;
        int selected = 0;
        int dragging_slider = -1;
        uint64_t last_press = 0;
        bool loaded = false;
        bool pending = false;
        enum Buttons : uint16_t { OK, CANCEL };
    };
}
