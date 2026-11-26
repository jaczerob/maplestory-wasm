#include "UIGameOptions.h"

#include "../UI.h"
#include "../Components/MapleButton.h"
#include "../../Net/Packets/GameSettingsPackets.h"
#include "nlnx/nx.hpp"

#include <algorithm>

namespace jrc
{
    namespace
    {
        constexpr int16_t LEFT = 112;
        constexpr int16_t row_y(int row) { return 35 + row * 30; }
        constexpr int16_t right(int row) { return row < 2 ? 172 : 218; }
        constexpr int16_t BUTTON_Y = -386;
        constexpr int CONTROLS = 6;
    }

    UIGameOptions::UIGameOptions() : draft(GameSettings::load()), baseline(draft), loaded(GameSettings::ready)
    {
        const auto src = nl::nx::ui["UIWindow2.img"]["OptionMenu"];
        background = {Texture(src["backgrnd"]), Texture(src["backgrnd2"]), Texture(src["backgrnd3"])};
        thumb = Texture(src["scroll"]["0"]);
        check = Texture(src["check"]);
        buttons[OK] = std::make_unique<MapleButton>(src["BtOK"], 0, BUTTON_Y);
        buttons[CANCEL] = std::make_unique<MapleButton>(src["BtCancle"], 0, BUTTON_Y);
        dimension = {283, 172};
        center_on_screen();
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

    void UIGameOptions::update_screen(int16_t width, int16_t height)
    {
        const bool touch = Constants::touch_first();
        auto* ok = static_cast<MapleButton*>(buttons[OK].get());
        auto* cancel_button = static_cast<MapleButton*>(buttons[CANCEL].get());
        const auto size = touch ? Point<int16_t>(55, 22) : Point<int16_t>();
        ok->set_position(touch ? Point<int16_t>(-15, BUTTON_Y - 3) : Point<int16_t>(0, BUTTON_Y));
        cancel_button->set_position(touch ? Point<int16_t>(13, BUTTON_Y - 3) : Point<int16_t>(0, BUTTON_Y));
        ok->set_size(size);
        cancel_button->set_size(size);
        UIWindow::update_screen(width, height);
    }

    void UIGameOptions::draw(float) const
    {
        // Keep the original pixels and frame while omitting unused option rows.
        const int sections[][3] = {{0, 22, 0}, {142, 202, 22}, {262, 322, 82}, {528, 558, 142}};
        for (size_t section = 0; section < std::size(sections); ++section)
        {
            const auto& s = sections[section];
            for (size_t layer = 0; layer < background.size(); ++layer)
            {
                if (section >= 3 && layer == 2)
                    continue;
                background[layer].draw_clipped(position + Point<int16_t>(0, s[2] - s[0]),
                    {static_cast<int16_t>(position.y() + s[2]), static_cast<int16_t>(position.y() + s[2] + s[1] - s[0])});
            }
        }
        for (int row = 0; row < 4; ++row)
        {
            const int x = LEFT + (right(row) - LEFT) * draft.percent[row] / 100;
            thumb.draw(position + Point<int16_t>(x - thumb.width() / 2, row_y(row) - thumb.height() / 2));
        }
        if (draft.bgm_muted) check.draw(position + Point<int16_t>(230, 32));
        if (draft.sfx_muted) check.draw(position + Point<int16_t>(230, 62));
        UIWindow::draw(1.0f);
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

    void UIGameOptions::apply_draft()
    {
        draft.store();
        UI::get().apply_audio_settings();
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

    UIElement::CursorResult UIGameOptions::send_window_cursor(bool down, Point<int16_t> cursor)
    {
        const auto point = cursor - position;
        if (dragging_slider >= 0)
        {
            const int row = dragging_slider;
            change_percent(row, (point.x() - LEFT) * 100 / (right(row) - LEFT));
            if (!down) dragging_slider = -1;
            return {down ? Cursor::CLICKING : Cursor::IDLE, true};
        }
        if (down && last_press == UI::get().get_cursor_press_id())
            return {Cursor::CANCLICK, true};
        if (loaded)
        {
            const bool touch = Constants::touch_first();
            const int half_slider = touch ? 13 : 8;
            for (int row = 0; row < 4; ++row)
                if (Rectangle<int16_t>(LEFT - 14, right(row) + 14, row_y(row) - half_slider, row_y(row) + half_slider).contains(point))
                {
                    if (down)
                    {
                        dragging_slider = row;
                        change_percent(row, (point.x() - LEFT) * 100 / (right(row) - LEFT));
                    }
                    return {down ? Cursor::CLICKING : touch ? Cursor::CANGRAB : Cursor::CANCLICK, true};
                }
            for (int box = 0; box < 2; ++box)
            {
                const int x = 226;
                const int y = 28 + box * 30;
                const int padding = touch ? 8 : 0;
                if (Rectangle<int16_t>(x - padding, x + 14 + padding, y - padding, y + 14 + padding).contains(point))
                {
                    if (down && last_press != UI::get().get_cursor_press_id())
                    {
                        last_press = UI::get().get_cursor_press_id();
                        selected = box + 4;
                        if (box == 0) draft.bgm_muted = !draft.bgm_muted;
                        if (box == 1) draft.sfx_muted = !draft.sfx_muted;
                        apply_draft();
                    }
                    return {Cursor::CANCLICK, true};
                }
            }
        }
        return UIWindow::send_window_cursor(down, cursor);
    }

    bool UIGameOptions::remove_window_cursor(bool down, Point<int16_t> cursor)
    {
        if (dragging_slider >= 0)
        {
            send_window_cursor(down, cursor);
            return down;
        }
        return UIWindow::remove_window_cursor(down, cursor);
    }

    void UIGameOptions::send_key(int32_t key, bool pressed, bool escape)
    {
        if (!pressed || !active) return;
        if (escape)
        {
            cancel();
            active = false;
        }
        else if (key == KeyAction::RETURN) button_pressed(OK);
        else if (key == KeyAction::TAB)
        {
            if (loaded) selected = (selected + 1) % CONTROLS;
        }
        else if (loaded)
        {
            if (selected < 4 && (key == KeyAction::LEFT || key == KeyAction::RIGHT))
                change_percent(selected, draft.percent[selected] + (key == KeyAction::LEFT ? -1 : 1));
            else if (key == KeyAction::SPACE)
            {
                if (selected == 4) draft.bgm_muted = !draft.bgm_muted;
                if (selected == 5) draft.sfx_muted = !draft.sfx_muted;
                if (selected == 4 || selected == 5) apply_draft();
            }
        }
    }

    Button::State UIGameOptions::button_pressed(uint16_t id)
    {
        if (!active) return Button::NORMAL;
        if (id == OK)
        {
            committed = true;
            active = false;
            if (loaded) GameSettingsPacket(draft).dispatch();
        }
        else if (id == CANCEL)
        {
            cancel();
            active = false;
        }
        return Button::NORMAL;
    }

    void UIGameOptions::received()
    {
        loaded = true;
        draft = GameSettings::load();
        baseline = draft;
    }
}
