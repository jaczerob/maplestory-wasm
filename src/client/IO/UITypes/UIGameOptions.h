#pragma once

#include "../Components/PanelShell.h"
#include "../../Configuration.h"

#include <array>

namespace jrc
{
    // Audio and auto-potion options; edits apply immediately and roll back unless confirmed.
    class UIGameOptions : public UIPanel
    {
    public:
        static constexpr Type TYPE = GAMEOPTIONS;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        UIGameOptions();
        ~UIGameOptions() override;
        void send_key(int32_t key, bool pressed, bool escape) override;
        void received();

    protected:
        enum Buttons : uint16_t { OK, CANCEL, MUTE_BGM, MUTE_SFX };
        static constexpr int SLIDERS = 4;

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursor) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursor) override;
        // Screen rectangle of a slider track.
        Rectangle<int16_t> track(int row) const;

    private:
        void change_percent(int row, int value);
        void drag_to(int row, int16_t x);
        void toggle_mute(int box);
        void apply_draft();
        void sync_toggles();
        void cancel();

        GameSettings draft;
        GameSettings baseline;
        std::array<Text, SLIDERS> labels;
        std::array<Rectangle<int16_t>, SLIDERS> rows;
        std::array<Rectangle<int16_t>, SLIDERS> tracks;
        int16_t value_right = 0;
        int selected = 0;
        int dragging_slider = -1;
        bool loaded = false;
        bool committed = false;
    };
}
