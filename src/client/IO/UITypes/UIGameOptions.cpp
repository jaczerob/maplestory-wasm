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
    }

    UIGameOptions::UIGameOptions() : draft(GameSettings::load()), baseline(draft), loaded(GameSettings::ready)
    {
        const auto src = nl::nx::ui["UIWindow2.img"]["OptionMenu"];
        background = {Texture(src["backgrnd"]), Texture(src["backgrnd2"]), Texture(src["backgrnd3"])};
        thumb = Texture(src["scroll"]["0"]);
        check = Texture(src["check"]);
        buttons[OK] = std::make_unique<MapleButton>(src["BtOK"], 0, -386);
        buttons[CANCEL] = std::make_unique<MapleButton>(src["BtCancle"], 0, -386);
        dimension = {283, 172};
        set_default_position({static_cast<int16_t>((Constants::viewwidth() - dimension.x()) / 2),
            static_cast<int16_t>((Constants::viewheight() - dimension.y()) / 2)});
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

    void UIGameOptions::draw(float) const
    {
        // Keep the original pixels and frame while omitting unused option rows.
        const int sections[][3] = {{0, 22, 0}, {142, 202, 22}, {262, 322, 82},
            {528, 558, 142}};
        for (size_t section = 0; section < std::size(sections); ++section)
        {
            const auto& s = sections[section];
            for (size_t layer = 0; layer < background.size(); ++layer)
            {
                if (section == 3 && layer == 2)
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
        if (loaded)
        {
            for (int row = 0; row < 4; ++row)
                if (Rectangle<int16_t>(LEFT - 14, right(row) + 14, row_y(row) - 8, row_y(row) + 8).contains(point))
                {
                    if (down)
                    {
                        dragging_slider = row;
                        change_percent(row, (point.x() - LEFT) * 100 / (right(row) - LEFT));
                    }
                    return {down ? Cursor::CLICKING : Cursor::CANCLICK, true};
                }
            for (int box = 0; box < 2; ++box)
            {
                const int x = 226;
                const int y = 28 + box * 30;
                if (Rectangle<int16_t>(x, x + 14, y, y + 14).contains(point))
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
        else if (loaded)
        {
            if (key == KeyAction::TAB) selected = (selected + 1) % 6;
            else if (selected < 4 && (key == KeyAction::LEFT || key == KeyAction::RIGHT))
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
        if (id == OK && loaded)
        {
            committed = true;
            active = false;
            GameSettingsPacket(draft).dispatch();
        }
        else if (id == OK || id == CANCEL)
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
