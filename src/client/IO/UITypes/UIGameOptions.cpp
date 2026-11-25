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
        constexpr int16_t HUD_X = 93, HUD_Y = 149, HUD_WIDTH = 147;
        int16_t hud_height() { return Constants::touch_first() ? 24 : 17; }
        Rectangle<int16_t> hud_field() { return {HUD_X, HUD_X + HUD_WIDTH, HUD_Y, HUD_Y + hud_height()}; }
        Rectangle<int16_t> hud_list() { return {HUD_X, HUD_X + HUD_WIDTH, HUD_Y - 2 * hud_height(), HUD_Y - 1}; }
    }

    UIGameOptions::UIGameOptions() : draft(GameSettings::load()), baseline(draft), loaded(GameSettings::ready)
    {
        const auto src = nl::nx::ui["UIWindow2.img"]["OptionMenu"];
        background = {Texture(src["backgrnd"]), Texture(src["backgrnd2"]), Texture(src["backgrnd3"])};
        thumb = Texture(src["scroll"]["0"]);
        check = Texture(src["check"]);
        const auto combo = nl::nx::ui["Basic.img"]["ComboBox"];
        const char* states[] = {"normal", "mouseOver", "selected"};
        for (size_t state = 0; state < hud_frame.size(); ++state)
            for (size_t part = 0; part < hud_frame[state].size(); ++part)
                hud_frame[state][part] = combo[states[state]][std::to_string(part)];
        buttons[OK] = std::make_unique<MapleButton>(src["BtOK"], 0, -356);
        buttons[CANCEL] = std::make_unique<MapleButton>(src["BtCancle"], 0, -356);
        hud_choice = draft_hud == HudStyle::CLASSIC ? 1 : 0;
        dimension = {283, 202};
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
        ok->set_position(touch ? Point<int16_t>(-15, -359) : Point<int16_t>(0, -356));
        cancel_button->set_position(touch ? Point<int16_t>(13, -359) : Point<int16_t>(0, -356));
        ok->set_size(size);
        cancel_button->set_size(size);
        UIWindow::update_screen(width, height);
    }

    void UIGameOptions::draw(float) const
    {
        // Keep the original pixels and frame while omitting unused option rows.
        const int sections[][3] = {{0, 22, 0}, {142, 202, 22}, {262, 322, 82},
            {262, 292, 142}, {528, 558, 172}};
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
        draw_hud_selector();
    }

    void UIGameOptions::draw_hud_selector() const
    {
        const auto& row = background[2];
        row.draw_clipped(position, {static_cast<int16_t>(position.y() + 142),
            static_cast<int16_t>(position.y() + 172)});
        const auto clear_row = [&](Rectangle<int16_t> source, Point<int16_t> target, int16_t width)
        {
            row.draw_region({position + target + row.get_origin() - source.getlt(),
                Point<int16_t>(width, source.height())}, source);
        };
        // Keep the native row bevels while replacing its baked BGM label and controls.
        clear_row({8, 16, 124, 147}, {18, 146}, 34);
        clear_row({55, 57, 123, 147}, {66, 145}, 203);
        Text(Text::A11M, Text::CENTER, Text::WHITE, "HUD")
            .draw(position + Point<int16_t>(34, 147));
        const auto& frame = hud_frame[hud_open || selected == 6 ? 2 : hud_hover ? 1 : 0];
        const Point<int16_t> field = position + Point<int16_t>(HUD_X, HUD_Y);
        frame[0].draw({field + frame[0].get_origin(), Point<int16_t>(frame[0].width(), hud_height())});
        frame[1].draw({field + Point<int16_t>(frame[0].width(), 0) + frame[1].get_origin(),
            Point<int16_t>(HUD_WIDTH - frame[0].width() - frame[2].width(), hud_height())});
        frame[2].draw({field + Point<int16_t>(HUD_WIDTH - frame[2].width(), 0) + frame[2].get_origin(),
            Point<int16_t>(frame[2].width(), hud_height())});
        Text(Text::A11M, Text::LEFT, Text::DARKGREY, draft_hud == HudStyle::CLASSIC ? "Classic" : "Modern")
            .draw(field + Point<int16_t>(5, 0));
        if (hud_open)
            for (int row = 0; row < 2; ++row)
            {
                const Point<int16_t> point = position + Point<int16_t>(HUD_X, HUD_Y - (2 - row) * hud_height());
                const auto& texture = hud_frame[row == hud_choice ? 2 : 0][1];
                texture.draw({point + texture.get_origin(), Point<int16_t>(HUD_WIDTH, hud_height())});
                Text(Text::A11M, Text::LEFT, Text::DARKGREY, row == 0 ? "Modern" : "Classic")
                    .draw(point + Point<int16_t>(5, 0));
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
        hud_hover = hud_field().contains(point);
        if (hud_open && hud_list().contains(point))
        {
            hud_choice = (point.y() - HUD_Y + 2 * hud_height()) / hud_height();
            if (down && last_press != UI::get().get_cursor_press_id())
            {
                last_press = UI::get().get_cursor_press_id();
                draft_hud = hud_choice == 0 ? HudStyle::MODERN : HudStyle::CLASSIC;
                hud_open = false;
            }
            return {Cursor::CANCLICK, true};
        }
        if (hud_hover)
        {
            if (down && last_press != UI::get().get_cursor_press_id())
            {
                last_press = UI::get().get_cursor_press_id();
                selected = 6;
                hud_choice = draft_hud == HudStyle::CLASSIC ? 1 : 0;
                hud_open = !hud_open;
            }
            return {Cursor::CANCLICK, true};
        }
        if (hud_open && down) hud_open = false;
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
        hud_hover = false;
        if (hud_open && down && !hud_list().contains(cursor - position) && !hud_field().contains(cursor - position))
            hud_open = false;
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
            if (hud_open) { hud_open = false; return; }
            cancel();
            active = false;
        }
        else if (key == KeyAction::RETURN && hud_open)
        {
            draft_hud = hud_choice == 0 ? HudStyle::MODERN : HudStyle::CLASSIC;
            hud_open = false;
        }
        else if (key == KeyAction::RETURN) button_pressed(OK);
        else if (key == KeyAction::TAB)
        {
            selected = loaded ? (selected + 1) % 7 : 6;
            hud_open = false;
        }
        else if (selected == 6)
        {
            if (key == KeyAction::SPACE) hud_open = !hud_open;
            else if (key == KeyAction::LEFT || key == KeyAction::RIGHT || key == KeyAction::UP || key == KeyAction::DOWN)
            {
                hud_choice = 1 - hud_choice;
                if (!hud_open) draft_hud = hud_choice == 0 ? HudStyle::MODERN : HudStyle::CLASSIC;
            }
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
            set_hud_style(draft_hud);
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
