#include "UIGameOptions.h"

#include "../UI.h"
#include "../Components/TextFit.h"
#include "../Components/UIIcons.h"
#include "../Components/UIStyle.h"
#include "../../Net/Packets/GameSettingsPackets.h"

#include <algorithm>
#include <string>

namespace jrc
{
    namespace
    {
        // Four sliders, then the BGM and SFX mute toggles.
        constexpr int CONTROLS = 6;
        constexpr std::array<const char*, 4> LABELS{"BGM volume", "Effect volume", "Auto HP %", "Auto MP %"};
    }

    UIGameOptions::UIGameOptions() : UIPanel("Game Options"), draft(GameSettings::load()), baseline(draft),
        loaded(GameSettings::ready)
    {
        for (int row = 0; row < SLIDERS; ++row)
            labels[row] = Text(Text::A12M, Text::LEFT, Text::SLATE, LABELS[row]);
        buttons[OK] = std::make_unique<PanelButton>(PanelButton::BUTTON, "OK");
        buttons[CANCEL] = std::make_unique<PanelButton>(PanelButton::BUTTON, "Cancel", PanelButton::SECONDARY);
        buttons[MUTE_BGM] = std::make_unique<PanelButton>(PanelButton::TOGGLE, "Mute");
        buttons[MUTE_SFX] = std::make_unique<PanelButton>(PanelButton::TOGGLE, "Mute");
        sync_toggles();
        update_screen(Constants::viewwidth(), Constants::viewheight());
        if (!loaded && !GameSettings::loading)
        {
            GameSettings::loading = true;
            GameSettingsPacket().dispatch();
        }
    }

    UIGameOptions::~UIGameOptions()
    {
        if (!committed)
            cancel();
    }

    void UIGameOptions::layout_content()
    {
        const auto area = content();
        const int16_t gap = Constants::ui_pixels(8);
        const int16_t target = Constants::ui_pixels(44);
        const int16_t toggle = Constants::ui_pixels(72);
        const int16_t action = Constants::ui_pixels(96);
        int16_t label_width = 0;
        for (const auto& label : labels)
            label_width = std::max(label_width, label.width());

        // Rows shrink only when the panel is too short for the 44 px target.
        const auto row_height = static_cast<int16_t>(std::clamp((area.height() - target - gap) / SLIDERS, 0, +target));
        const auto track_left = static_cast<int16_t>(area.l() + label_width + 2 * gap);
        // Right to left: mute toggle, percent value, track.
        value_right = static_cast<int16_t>(area.r() - toggle - gap);
        const auto track_right = static_cast<int16_t>(std::max<int>(track_left, value_right - target - gap));
        for (int row = 0; row < SLIDERS; ++row)
        {
            const auto top = static_cast<int16_t>(area.t() + row * row_height);
            rows[row] = {area.l(), area.r(), top, static_cast<int16_t>(top + row_height)};
            tracks[row] = {track_left, track_right, top, static_cast<int16_t>(top + row_height)};
        }
        const auto place = [this](uint16_t id, Rectangle<int16_t> screen) {
            static_cast<PanelButton&>(*buttons.at(id)).set_area({screen.getlt() - position, screen.getrb() - position});
        };
        for (int box = 0; box < 2; ++box)
            place(MUTE_BGM + box, {static_cast<int16_t>(area.r() - toggle), area.r(), rows[box].t(), rows[box].b()});
        const auto bottom = area.b();
        place(OK, {static_cast<int16_t>(area.r() - action), area.r(), static_cast<int16_t>(bottom - target), bottom});
        place(CANCEL, {static_cast<int16_t>(area.r() - 2 * action - gap), static_cast<int16_t>(area.r() - action - gap),
            static_cast<int16_t>(bottom - target), bottom});
    }

    Rectangle<int16_t> UIGameOptions::track(int row) const
    {
        return tracks[row];
    }

    void UIGameOptions::draw_content(float) const
    {
        const int16_t bar = Constants::ui_pixels(6);
        const int16_t knob = Constants::ui_pixels(20);
        for (int row = 0; row < SLIDERS; ++row)
        {
            const auto& area = tracks[row];
            const int16_t middle = area.get_vertical().center();
            draw_text_in(labels[row], rows[row], Text::LEFT);
            const Rectangle<int16_t> groove(area.l(), area.r(), static_cast<int16_t>(middle - bar / 2),
                static_cast<int16_t>(middle + bar / 2));
            UIStyle::draw_rounded(groove, bar / 2, UIStyle::DIVIDER);
            const auto x = static_cast<int16_t>(area.l() + area.width() * draft.percent[row] / 100);
            if (x > area.l())
                UIStyle::draw_rounded({area.l(), x, groove.t(), groove.b()}, bar / 2, UIStyle::STEEL);
            const Rectangle<int16_t> thumb(static_cast<int16_t>(x - knob / 2), static_cast<int16_t>(x + knob / 2),
                static_cast<int16_t>(middle - knob / 2), static_cast<int16_t>(middle + knob / 2));
            UIStyle::draw_circle(thumb, row == selected ? UIStyle::ORANGE : UIStyle::STEEL);
            UIStyle::draw_circle(UIIcons::glyph_bounds(thumb), Color::WHITE);
            Text value(Text::A12M, Text::RIGHT, Text::SLATE, std::to_string(draft.percent[row]) + "%");
            draw_text_in(value, {static_cast<int16_t>(value_right - Constants::ui_pixels(44)), value_right, area.t(),
                area.b()}, Text::RIGHT);
        }
        if (selected >= SLIDERS)
        {
            const auto focus = buttons.at(MUTE_BGM + selected - SLIDERS)->bounds(position);
            UIStyle::draw_outline({static_cast<int16_t>(focus.l() - 2), static_cast<int16_t>(focus.r() + 2),
                static_cast<int16_t>(focus.t() - 2), static_cast<int16_t>(focus.b() + 2)},
                UIStyle::CARD_RADIUS, 2, UIStyle::ORANGE);
        }
    }

    void UIGameOptions::change_percent(int row, int value)
    {
        selected = row;
        const auto percent = static_cast<uint8_t>(std::clamp(value, 0, 100));
        if (draft.percent[row] != percent)
        {
            draft.percent[row] = percent;
            apply_draft();
        }
    }

    void UIGameOptions::drag_to(int row, int16_t x)
    {
        const auto& area = tracks[row];
        change_percent(row, area.width() > 0 ? (x - area.l()) * 100 / area.width() : 0);
    }

    void UIGameOptions::toggle_mute(int box)
    {
        selected = SLIDERS + box;
        if (box == 0) draft.bgm_muted = !draft.bgm_muted;
        else draft.sfx_muted = !draft.sfx_muted;
        apply_draft();
    }

    void UIGameOptions::apply_draft()
    {
        draft.store();
        UI::get().apply_audio_settings();
        sync_toggles();
    }

    void UIGameOptions::sync_toggles()
    {
        static_cast<PanelButton&>(*buttons.at(MUTE_BGM)).set_selected(draft.bgm_muted);
        static_cast<PanelButton&>(*buttons.at(MUTE_SFX)).set_selected(draft.sfx_muted);
    }

    void UIGameOptions::cancel()
    {
        if (draft.percent != baseline.percent || draft.bgm_muted != baseline.bgm_muted ||
            draft.sfx_muted != baseline.sfx_muted)
        {
            baseline.store();
            UI::get().apply_audio_settings();
        }
        draft = baseline;
    }

    void UIGameOptions::close()
    {
        cancel();
        UIPanel::close();
    }

    UIElement::CursorResult UIGameOptions::send_window_cursor(bool down, Point<int16_t> cursor)
    {
        if (dragging_slider >= 0)
        {
            drag_to(dragging_slider, cursor.x());
            if (!down) dragging_slider = -1;
            return {down ? Cursor::CLICKING : Cursor::IDLE, true};
        }
        if (loaded)
        {
            const int16_t reach = Constants::ui_pixels(10);
            for (int row = 0; row < SLIDERS; ++row)
            {
                const auto& area = tracks[row];
                if (!Rectangle<int16_t>(static_cast<int16_t>(area.l() - reach), static_cast<int16_t>(area.r() + reach),
                    area.t(), area.b()).contains(cursor))
                    continue;
                if (down)
                {
                    dragging_slider = row;
                    drag_to(row, cursor.x());
                }
                return {down ? Cursor::CLICKING : Constants::touch_first() ? Cursor::CANGRAB : Cursor::CANCLICK, true};
            }
        }
        return UIPanel::send_window_cursor(down, cursor);
    }

    bool UIGameOptions::remove_window_cursor(bool down, Point<int16_t> cursor)
    {
        if (dragging_slider >= 0)
        {
            send_window_cursor(down, cursor);
            return down;
        }
        return UIPanel::remove_window_cursor(down, cursor);
    }

    void UIGameOptions::send_key(int32_t key, bool pressed, bool escape)
    {
        if (!pressed || !active) return;
        if (escape) close();
        else if (key == KeyAction::RETURN) button_pressed(OK);
        else if (key == KeyAction::TAB)
        {
            if (loaded) selected = (selected + 1) % CONTROLS;
        }
        else if (loaded)
        {
            if (selected < SLIDERS && (key == KeyAction::LEFT || key == KeyAction::RIGHT))
                change_percent(selected, draft.percent[selected] + (key == KeyAction::LEFT ? -1 : 1));
            else if (key == KeyAction::SPACE && selected >= SLIDERS)
                toggle_mute(selected - SLIDERS);
        }
    }

    Button::State UIGameOptions::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        switch (id)
        {
        case OK:
            committed = true;
            deactivate();
            if (loaded) GameSettingsPacket(draft).dispatch();
            break;
        case CANCEL:
            close();
            break;
        case MUTE_BGM:
        case MUTE_SFX:
            if (loaded) toggle_mute(id - MUTE_BGM);
            break;
        default:
            break;
        }
        return Button::NORMAL;
    }

    void UIGameOptions::received()
    {
        loaded = true;
        draft = GameSettings::load();
        baseline = draft;
        sync_toggles();
    }
}
