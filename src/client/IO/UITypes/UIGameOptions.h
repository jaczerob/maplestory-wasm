#pragma once

#include "../Components/PanelShell.h"
#include "../../Configuration.h"

#include <array>
#include <string>
#include <vector>

namespace jrc
{
    // Options sections in navigation order. KEYS to CHAT are the key config panel's groups; it shows the same navigation.
    enum class OptionsSection : size_t { GAME, KEYS, QUICK_SLOTS, HOTKEYS, CHAT, SOUND };
    const std::vector<std::string>& options_sections();
    constexpr bool is_key_section(size_t section)
    {
        return section >= static_cast<size_t>(OptionsSection::KEYS) && section <= static_cast<size_t>(OptionsSection::CHAT);
    }

    // Options: auto-potion (Game) and audio (Sound) sections; edits apply immediately and roll back unless confirmed.
    class UIGameOptions : public UIPanel
    {
    public:
        static constexpr Type TYPE = GAMEOPTIONS;
        static constexpr bool FOCUSED = true;
        static constexpr bool TOGGLED = false;

        explicit UIGameOptions(OptionsSection section = OptionsSection::GAME);
        ~UIGameOptions() override;
        void send_key(int32_t key, bool pressed, bool escape) override;
        void received();

    protected:
        enum Buttons : uint16_t { OK, CANCEL, MUTE_BGM, MUTE_SFX };
        static constexpr int SLIDERS = 4;

        void close() override;
        void layout_content() override;
        void draw_content(float alpha) const override;
        void tab_changed(size_t tab) override;
        Button::State button_pressed(uint16_t id) override;
        CursorResult send_window_cursor(bool down, Point<int16_t> cursor) override;
        bool remove_window_cursor(bool down, Point<int16_t> cursor) override;
        // Screen rectangle of a slider track (GameSettings::Percent order); empty outside its section.
        Rectangle<int16_t> track(int row) const;
        // Section bands of the current section.
        const std::vector<Rectangle<int16_t>>& bands() const { return band_rects; }
        // Screen rectangle of a mute toggle's label; empty outside its section.
        Rectangle<int16_t> mute_label_rect(int box) const { return mute_labels[box]; }

    private:
        // Sliders and toggles of the current section, in Tab order.
        std::vector<int> controls() const;
        void change_percent(int row, int value);
        void drag_to(int row, int16_t x);
        void toggle_mute(int box);
        void apply_draft();
        void sync_toggles();
        void cancel();
        void commit();

        GameSettings draft;
        GameSettings baseline;
        std::array<Text, SLIDERS> labels;
        std::array<Text, 5> ticks;
        Text mute_label;
        std::vector<Text> band_labels;
        std::vector<Rectangle<int16_t>> band_rects;
        std::array<Rectangle<int16_t>, SLIDERS> rows;
        std::array<Rectangle<int16_t>, SLIDERS> tracks;
        std::array<Rectangle<int16_t>, SLIDERS> values;
        std::array<Rectangle<int16_t>, 2> mute_labels;
        int selected = 0;
        int dragging_slider = -1;
        bool loaded = false;
        bool committed = false;
    };
}
