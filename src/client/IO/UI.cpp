//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#include "UI.h"
#include "../Gameplay/Stage.h"

#include "UIStateLogin.h"
#include "UIStateGame.h"
#include "UITypes/UIActionBar.h"
#include "UITypes/UIKeyConfig.h"
#include "UITypes/UIQuickSlot.h"
#include "UITypes/UINotice.h"
#include "UITypes/UIWorldMap.h"
#include "Window.h"
#include "../Audio/Audio.h"
#include "../Console.h"
#include "../Configuration.h"
#include "../Graphics/GraphicsGL.h"

#include <GLFW/glfw3.h>
#include <list>

#ifdef MS_PLATFORM_WASM
#include <emscripten.h>
#endif

namespace jrc
{
    UI::UI()
    {
        state = std::make_unique<UIStateNull>();
        cursor_press_id = 0;
        enabled = true;
        quitted = false;
    }

    void UI::init()
    {
        cursor.init();
        change_state(LOGIN);
    }

    void UI::draw(float alpha) const
    {
        state->draw(alpha, cursor.get_position());

        scrollingnotice.draw(alpha);
        if (Constants::portrait_blocked())
        {
            static UIRotationNotice notice;
            notice.update_screen(Constants::viewwidth(), Constants::viewheight());
            notice.draw(alpha);
        }
        else if (!Constants::touch_first())
            cursor.draw(alpha);
    }

    void UI::update()
    {
#ifdef MS_PLATFORM_WASM
        browser_fields.clear();
        browser_field_owner = nullptr;
#endif
        state->update();
#ifdef MS_PLATFORM_WASM
        sync_browser_fields();
#endif

        scrollingnotice.update();
        cursor.update();
    }

    void UI::enable()
    {
        enabled = true;
    }

    void UI::disable()
    {
        enabled = false;
        cancel_touch();
    }

    void UI::change_state(State id)
    {
        cancel_touch();
        remove_textfield();
        is_key_down.clear();
#ifdef MS_PLATFORM_WASM
        const bool shop_changed = Constants::fit_shop_ui(id == CASHSHOP);
        // The entry screens and the game share the 640 x 360 unit zoom; the Cash Shop fits its art instead.
        if (Constants::zoom_game_ui(id != CASHSHOP) || shop_changed)
            GraphicsGL::get().set_screensize(Constants::viewwidth(), Constants::viewheight());
#endif
        switch (id)
        {
        case LOGIN:
            state = std::make_unique<UIStateLogin>();
            break;
        case CASHSHOP:
            state = std::make_unique<UIStateGame>(true);
            break;
        case GAME:
            state = std::make_unique<UIStateGame>();
            break;
        }
    }

    void UI::quit()
    {
        quitted = true;
#ifdef MS_PLATFORM_WASM
        EM_ASM({ window.location.reload(); });
#endif
    }

    bool UI::not_quitted() const
    {
        return !quitted;
    }

    uint64_t UI::get_cursor_press_id() const
    {
        return cursor_press_id;
    }

    void UI::send_cursor(Point<int16_t> cursorpos, Cursor::State cursorstate)
    {
        if (Constants::portrait_blocked()) return;
        Cursor::State nextstate = state->send_cursor(cursorstate, cursorpos);
        cursor.set_state(nextstate);
        cursor.set_position(cursorpos);
    }

    void UI::send_cursor(bool pressed)
    {
        if (Constants::portrait_blocked()) return;
        if (pressed && enabled)
        {
            cursor_press_id++;
        }

        Cursor::State cursorstate = (pressed && enabled) ?
            Cursor::CLICKING :
            Cursor::IDLE;
        Point<int16_t> cursorpos = cursor.get_position();
        send_cursor(cursorpos, cursorstate);

        if (focusedtextfield && pressed)
        {
            Cursor::State tstate = focusedtextfield->send_cursor(cursorpos, pressed);
            switch (tstate)
            {
            case Cursor::IDLE:
                focusedtextfield = {};
                break;
            default:
                break;
            }
        }
    }

    void UI::send_cursor(Point<int16_t> pos)
    {
        send_cursor(pos, cursor.get_state());
    }

    void UI::doubleclick()
    {
        if (!enabled)
        {
            return;
        }

        Point<int16_t> pos = cursor.get_position();
        state->doubleclick(pos);
    }

    void UI::cancel_touch()
    {
        state->cancel_touch_controls();
        cancel_primary_touch();
        last_tap_time = -1;
    }

    void UI::cancel_primary_touch()
    {
        if (primary_touch != -1) state->clear_primary_touch();
        if (touch_dragging)
        {
            state->cancel_drag();
            state->send_cursor(Cursor::IDLE, last_touch);
            cursor.set_state(Cursor::IDLE);
        }
        primary_touch = -1;
        touch_modal_owner = nullptr;
        touch_target = nullptr;
        touch_dragging = false;
        touch_moved = false;
        touch_scroll_delta = 0;
    }

    void UI::send_touch(int id, TouchPhase phase, Point<int16_t> pos)
    {
        if (touch_revision != Constants::viewport_revision())
        {
            cancel_touch();
            touch_revision = Constants::viewport_revision();
        }
        if (Constants::portrait_blocked() || !enabled || !foreground) return;
        if (state->touch_controls_pointer(id, phase, pos)) return;
        if (phase == TouchPhase::Down && primary_touch == -1)
        {
            primary_touch = id;
            touch_start = last_touch = pos;
            touch_modal_owner = state->active_modal();
            touch_target = state->get_front(pos);
            touch_down_time = glfwGetTime();
            state->begin_primary_touch(pos);
        }
        if (id != primary_touch) return;
        if (touch_modal_owner != state->active_modal() ||
            (phase == TouchPhase::Up && !touch_dragging && touch_target != state->get_front(touch_start)))
        {
            cancel_primary_touch();
            return;
        }
        const int dx = pos.x() - touch_start.x();
        const int dy = pos.y() - touch_start.y();
        const int threshold = Constants::ui_pixels(8);
        const bool moved = dx * static_cast<int64_t>(dx) + dy * static_cast<int64_t>(dy) > threshold * threshold;
        switch (phase)
        {
        case TouchPhase::Down:
            break;
        case TouchPhase::Move:
            if (moved && !touch_moved)
            {
                touch_moved = true;
                send_cursor(touch_start, Cursor::IDLE);
                touch_dragging = cursor.get_state() == Cursor::CANGRAB;
                if (touch_dragging) send_cursor(true);
            }
            if (touch_dragging)
                send_cursor(pos);
            else if (touch_moved)
            {
                touch_scroll_delta += pos.y() - last_touch.y();
                const int interval = Constants::ui_pixels(20);
                const int steps = std::clamp(touch_scroll_delta / interval, -8, 8);
                for (int i = 0; i < std::abs(steps); ++i)
                    state->send_scroll(touch_start, steps > 0 ? 1.0 : -1.0);
                touch_scroll_delta %= interval;
            }
            if (touch_dragging || touch_moved) last_touch = pos;
            break;
        case TouchPhase::Up:
            if (touch_dragging)
            {
                send_cursor(pos);
                send_cursor(false);
                touch_dragging = false;
            }
            else if (!touch_moved && !moved)
            {
                send_cursor(touch_start, Cursor::IDLE);
                const auto now = glfwGetTime();
                if (cursor.get_state() != Cursor::CANGRAB)
                {
                    state->validate_primary_touch(pos);
                    send_cursor(true);
                    send_cursor(false);
                    if (state->active_modal()) state->cancel_touch_controls();
                    last_tap_time = -1;
                }
                else if (now - touch_down_time >= 0.55)
                {
                    rightclick();
                    last_tap_time = -1;
                }
                else
                {
                    const auto* target = state->get_front(touch_start);
                    const auto target_type = target ? target->get_type() : UIElement::NONE;
                    if (target_type == last_tap_type && last_tap_time >= 0 && now - last_tap_time <= 0.35 &&
                        std::abs(last_tap.x() - touch_start.x()) <= threshold &&
                        std::abs(last_tap.y() - touch_start.y()) <= threshold)
                    {
                        cancel_drag();
                        doubleclick();
                        last_tap_time = -1;
                    }
                    else
                    {
                        last_tap = touch_start;
                        last_tap_type = target_type;
                        last_tap_time = now;
                    }
                }
            }
            cancel_primary_touch();
            break;
        case TouchPhase::Cancel:
            cancel_primary_touch();
            break;
        }
    }

    void UI::send_scroll(double yoffset)
    {
        if (!enabled || Constants::portrait_blocked())
        {
            return;
        }

        state->send_scroll(cursor.get_position(), yoffset);
    }

    void UI::send_focus(int focused)
    {
        if (!focused) cancel_touch();
        foreground = focused != 0;
        Stage::get().set_foreground(focused != 0);
        apply_audio_settings();
    }

    void UI::apply_audio_settings()
    {
        Sound::set_sfxvolume(!foreground || Setting<SFXMuted>::get().load() ? 0 : Setting<SFXVolume>::get().load());
        Music::set_bgmvolume(!foreground || Setting<BGMMuted>::get().load() ? 0 : Setting<BGMVolume>::get().load());
    }

    void UI::send_close()
    {
        state->send_close();
    }

    void UI::cancel_drag()
    {
        state->cancel_drag();
    }

    void UI::rightclick()
    {
        if (!enabled)
        {
            return;
        }

        state->rightclick(cursor.get_position());
    }

    void UI::send_key(int32_t keycode, bool pressed)
    {
        if ((!enabled || Constants::portrait_blocked()) && pressed)
            return;
        if (!pressed)
        {
            const auto mapping = keyboard.get_mapping(keycode);
            if (mapping.type == KeyType::ACTION && state->release_game_action(mapping.action))
            {
                is_key_down[keycode] = false;
                return;
            }
        }
        if (quickslot_keys_down.count(keycode))
        {
            if (!pressed)
                quickslot_keys_down.erase(keycode);
            is_key_down[keycode] = pressed;
            return;
        }
        bool escape = keycode == GLFW_KEY_ESCAPE;
        static const std::list<UIElement::Type> escape_types = {
            UIElement::WORLDMAP,
            UIElement::KEYCONFIG,
            UIElement::QUICKSLOTCONFIG,
            UIElement::NPCTALK,
            UIElement::SHOP,
            UIElement::ITEMINVENTORY,
            UIElement::EQUIPINVENTORY,
            UIElement::SKILLBOOK,
            UIElement::PARTY,
            UIElement::CHANNEL,
            UIElement::BUDDYLIST,
            UIElement::GUILD,
            UIElement::MESSENGER,
            UIElement::MONSTERBOOK,
            UIElement::MAILBOX,
            UIElement::FAMILY,
            UIElement::REPORT,
            UIElement::GMTOOLS,
            UIElement::PETIGNORE,
            UIElement::GUILDRANKING,
            UIElement::PLAYERMENU,
            UIElement::CHARINFO,
            UIElement::STATSINFO,
            UIElement::QUESTLOG,
            UIElement::NOTICE,
            UIElement::CASHDIALOG,
            UIElement::CASHSHOP,
            UIElement::MAINMENU,
            UIElement::SYSTEMMENU,
            UIElement::GAMEOPTIONS
        };
        UIElement* front = state->get_front(escape_types);

        if (escape)
        {
            if (front)
            {
                front->send_key(0, pressed, true);
            }
            else
            {
                state->send_key(KeyType::NONE, 0, pressed, true);
            }

            is_key_down[keycode] = pressed;
            return;
        }

        if (front && front->get_type() == UIElement::GAMEOPTIONS)
        {
            Keyboard::Mapping mapping = keyboard.get_text_mapping(keycode, shift_held());
            bool navigates_options = mapping.type == KeyType::ACTION &&
                (mapping.action == KeyAction::TAB || mapping.action == KeyAction::SPACE ||
                 mapping.action == KeyAction::RETURN || mapping.action == KeyAction::LEFT ||
                 mapping.action == KeyAction::RIGHT || mapping.action == KeyAction::UP ||
                 mapping.action == KeyAction::DOWN);
            if (navigates_options)
            {
                front->send_key(mapping.action, pressed, false);
                is_key_down[keycode] = pressed;
                return;
            }
        }

        if (pressed)
        {
            // The quick slot editor and a key config row waiting for a key take the press.
            const auto front = state->get_front(
                std::list<UIElement::Type>{UIElement::NOTICE, UIElement::QUICKSLOTCONFIG, UIElement::KEYCONFIG});
            auto quickslot = get_element<UIQuickSlot>();
            auto keyconfig = get_element<UIKeyConfig>();
            const bool to_quickslot = quickslot && quickslot->is_active() && front == quickslot.get();
            if (to_quickslot || (keyconfig && keyconfig->is_capturing() && front == keyconfig.get()))
            {
                if (!is_key_down[keycode])
                {
                    if (to_quickslot) quickslot->assign_key(keycode);
                    else keyconfig->assign_key(keycode);
                    quickslot_keys_down.insert(keycode);
                }
                is_key_down[keycode] = true;
                return;
            }
        }

        if (focusedtextfield)
        {
            bool ctrl =
                is_key_down[keyboard.ctrlcode()] ||
                is_key_down[GLFW_KEY_RIGHT_CONTROL];
            if (ctrl)
            {
                if (!pressed)
                {
                    KeyAction::Id action = keyboard.get_ctrl_action(keycode);
                    switch (action)
                    {
                    case KeyAction::COPY:
                        Window::get().setclipboard(focusedtextfield->get_text());
                        break;
                    case KeyAction::PASTE:
                        focusedtextfield->add_string(Window::get().getclipboard());
                        break;
                    default:
                        break;
                    }
                }
            }
            else
            {
                Keyboard::Mapping mapping = keyboard.get_text_mapping(keycode, shift_held());
                focusedtextfield->send_key(mapping.type, mapping.action, pressed);
            }
        }
        else
        {
            Keyboard::Mapping mapping = keyboard.get_mapping(keycode);

            if (mapping.type)
            {
                const bool repeat_npcchat = pressed && is_key_down[keycode] &&
                    mapping.type == KeyType::ACTION && mapping.action == KeyAction::NPCCHAT;
                if (!repeat_npcchat)
                    state->send_key(mapping.type, mapping.action, pressed, escape);
                if (pressed && !is_key_down[keycode])
                    if (auto bar = get_element<UIActionBar>())
                        if (const auto key = keyboard.get_maple_key(keycode)) bar->flash(*key);
            }
            else if (pressed && keycode == GLFW_KEY_P)
            {
                // Some server keymaps leave Party unbound; keep the expected
                // default hotkey behavior for opening the Party UI.
                state->send_key(KeyType::MENU, KeyAction::PARTY, true, false);
            }
        }

        is_key_down[keycode] = pressed;
    }

    void UI::send_menu(KeyAction::Id action)
    {
        state->send_key(KeyType::MENU, action, true, false);
    }

    bool UI::send_action(KeyType::Id type, int32_t action, bool pressed)
    {
        if (pressed && (!enabled || Constants::portrait_blocked() || focusedtextfield)) return false;
        if (!pressed && type == KeyType::ITEM) return true;
        state->send_action(type, action, pressed);
        return true;
    }

    void UI::set_scrollnotice(const std::string& notice)
    {
        scrollingnotice.setnotice(notice);
    }

    void UI::focus_textfield(Textfield* tofocus)
    {
        state->cancel_touch_controls();
        if (focusedtextfield)
        {
            focusedtextfield->set_state(Textfield::NORMAL);
        }

        focusedtextfield = tofocus;
    }

    void UI::blur_textfield(Textfield* textfield)
    {
        if (focusedtextfield && focusedtextfield.get() == textfield)
        {
            focusedtextfield = {};
        }
    }

    void UI::remove_textfield()
    {
        if (focusedtextfield)
        {
            focusedtextfield->set_state(Textfield::NORMAL);
        }

        focusedtextfield = {};
    }

#ifdef MS_PLATFORM_WASM
    void UI::publish_browser_field(Textfield* field)
    {
        const auto registered = std::any_of(browser_fields.begin(), browser_fields.end(), [field](const PublishedField& entry) {
            return entry.field == field;
        });
        if (!registered) browser_fields.push_back({field, browser_field_owner});
    }

    void UI::retire_browser_field(Textfield* field)
    {
        browser_fields.erase(std::remove_if(browser_fields.begin(), browser_fields.end(), [field](const PublishedField& entry) {
            return entry.field == field;
        }), browser_fields.end());
        blur_textfield(field);
    }

    void UI::sync_browser_fields() const
    {
        EM_ASM({ window.MapleWasmUI?.input?.beginFields(); });
        if (enabled && !Constants::portrait_blocked())
        {
            const double scale_x = Constants::csswidth() / Constants::viewwidth();
            const double scale_y = Constants::cssheight() / Constants::viewheight();
            const auto& usable = Constants::usable_ui();
            const auto* modal = state->active_modal();
            for (const auto& [field, owner] : browser_fields)
            {
                if (modal && owner != modal) continue;
                const auto bounds = field->get_bounds();
                if (bounds.r() <= usable.l() || bounds.l() >= usable.r() ||
                    bounds.b() <= usable.t() || bounds.t() >= usable.b()) continue;
                EM_ASM({ window.MapleWasmUI?.input?.addField($0, $1, $2, $3, $4, $5, $6, UTF8ToString($7)); },
                    field->get_browser_id(), static_cast<int>(field->get_browser_input()), bounds.l() * scale_x,
                    (bounds.t() + Constants::VIEWYOFFSET) * scale_y, bounds.r() * scale_x,
                    (bounds.b() + Constants::VIEWYOFFSET) * scale_y, field->get_limit(), field->get_text().c_str());
            }
        }
        EM_ASM({ window.MapleWasmUI?.input?.endFields(); });
    }

    void UI::apply_browser_text(uint32_t id, int phase, const std::string& value, size_t caret)
    {
        if (!enabled || (Constants::portrait_blocked() && phase != 2)) return;
        const auto* modal = state->active_modal();
        const auto match = std::find_if(browser_fields.begin(), browser_fields.end(), [id, modal](const PublishedField& entry) {
            return entry.field->get_browser_id() == id && (!modal || modal == entry.owner);
        });
        if (match == browser_fields.end() || match->field->get_state() == Textfield::DISABLED) return;
        auto* field = match->field;
        if (phase == 3) field->set_state(Textfield::FOCUSED);
        if (field->get_state() != Textfield::FOCUSED) return;
        field->apply_browser_edit(value, caret);
        if (phase == 1) field->send_key(KeyType::ACTION, KeyAction::RETURN, true);
        else if (phase == 2) field->set_state(Textfield::NORMAL);
    }
#endif

    void UI::drag_icon(Icon* icon)
    {
        state->drag_icon(icon);
    }

    Keyboard& UI::get_keyboard()
    {
        return keyboard;
    }

    bool UI::shift_held() const
    {
        for (const int32_t key : {keyboard.shiftcode(), static_cast<int32_t>(GLFW_KEY_RIGHT_SHIFT)})
            if (const auto down = is_key_down.find(key); down != is_key_down.end() && down->second) return true;
        return false;
    }

    void UI::add_keymapping(uint8_t no, uint8_t type, int32_t action)
    {
        keyboard.assign(no, type, action);
    }

    void UI::clear_tooltip(Tooltip::Parent parent)
    {
        state->clear_tooltip(parent);
    }

    void UI::show_equip(Tooltip::Parent parent, int16_t slot)
    {
        state->show_equip(parent, slot);
    }

    void UI::show_item(Tooltip::Parent parent, int32_t item_id)
    {
        state->show_item(parent, item_id);
    }

    void UI::show_skill(Tooltip::Parent parent, int32_t skill_id,
        int32_t level, int32_t masterlevel, int64_t expiration) {

        state->show_skill(parent, skill_id, level, masterlevel, expiration);
    }

    void UI::show_text(Tooltip::Parent parent, const std::string& text)
    {
        state->show_text(parent, text);
    }

    void UI::show_map(Tooltip::Parent parent, const std::string& title,
        const std::string& description, int32_t mapid, bool bolded, bool portal) {

        state->show_map(parent, title, description, mapid, bolded, portal);
    }

    void UI::remove(UIElement::Type type)
    {
        remove_textfield();
        state->remove(type);
    }
}
