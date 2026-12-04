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
#pragma once
#include "Cursor.h"
#include "Keyboard.h"
#include "UIState.h"
#include "TouchPhase.h"

#include "Components/Icon.h"
#include "Components/Textfield.h"
#include "Components/ScrollingNotice.h"

#include "../Constants.h"
#include "../Template/Singleton.h"
#include "../Template/Optional.h"

#include <unordered_map>
#include <vector>
#include <unordered_set>

namespace jrc
{
    class UI : public Singleton<UI>
    {
    public:
        enum State
        {
            LOGIN,
            GAME,
            CASHSHOP
        };

        UI();

        void init();
        void draw(float alpha) const;
        void update();

        void enable();
        void disable();
        void change_state(State state);

        void quit();
        bool not_quitted() const;

        void send_cursor(Point<int16_t> pos);
        void send_cursor(bool pressed);
        void send_cursor(Point<int16_t> cursorpos, Cursor::State cursorstate);
        void send_focus(int focused);
        void apply_audio_settings();
        void send_scroll(double yoffset);
        void send_close();
        void cancel_drag();
        void rightclick();
        void doubleclick();
        void send_key(int32_t keycode, bool pressed);
        bool allows_shortcut(int32_t keycode);
        void send_menu(KeyAction::Id action);
        bool send_action(KeyType::Id type, int32_t action, bool pressed);
        bool accepts_touch_actions() const { return enabled && foreground && !focusedtextfield && !Constants::portrait_blocked(); }
        void send_touch(int id, TouchPhase phase, Point<int16_t> position);
        void cancel_touch();

#ifdef MS_PLATFORM_WASM
        void publish_browser_field(Textfield* field);
        void retire_browser_field(Textfield* field);
        void apply_browser_text(uint32_t id, int phase, const std::string& value, size_t caret);
        void set_browser_field_owner(UIElement* owner) { browser_field_owner = owner; }
#endif

        void set_scrollnotice(const std::string& notice);
        void focus_textfield(Textfield* textfield);
        void blur_textfield(Textfield* textfield);
        void remove_textfield();
        void drag_icon(Icon* icon);
        Keyboard& get_keyboard();
        // Whether either Shift key is down.
        bool shift_held() const;
        uint64_t get_cursor_press_id() const;

        void add_keymapping(uint8_t no, uint8_t type, int32_t action);

        void clear_tooltip(Tooltip::Parent parent);
        void show_equip(Tooltip::Parent parent, int16_t slot);
        void show_item(Tooltip::Parent parent, int32_t item_id);
        void show_skill(Tooltip::Parent parent, int32_t skill_id,
            int32_t level, int32_t masterlevel, int64_t expiration);
        void show_text(Tooltip::Parent parent, const std::string& text);
        void show_map(Tooltip::Parent parent, const std::string& title,
            const std::string& description, int32_t mapid, bool bolded, bool portal);

        template <class T, typename...Args>
        Optional<T> emplace(Args&&...args);
        template <class T>
        Optional<T> get_element();
        void remove(UIElement::Type type);

    private:
#ifdef MS_PLATFORM_WASM
        struct PublishedField { Textfield* field; UIElement* owner; };
        std::vector<PublishedField> browser_fields;
        UIElement* browser_field_owner = nullptr;
        void sync_browser_fields() const;
#endif
        std::unique_ptr<UIState> state;
        void cancel_primary_touch();
        Keyboard keyboard;
        Cursor cursor;
        ScrollingNotice scrollingnotice;

        Optional<Textfield> focusedtextfield;
        std::unordered_map<int32_t, bool> is_key_down;
        std::unordered_set<int32_t> quickslot_keys_down;
        uint64_t cursor_press_id;

        bool enabled;
        bool quitted;
        bool foreground = true;
        int primary_touch = -1;
        const UIElement* touch_modal_owner = nullptr;
        const UIElement* touch_target = nullptr;
        Point<int16_t> touch_start;
        Point<int16_t> last_touch;
        Point<int16_t> last_tap;
        UIElement::Type last_tap_type = UIElement::NONE;
        double touch_down_time = 0;
        double last_tap_time = -1;
        uint32_t touch_revision = 0;
        bool touch_moved = false;
        bool touch_dragging = false;
        int touch_scroll_delta = 0;
    };

    inline bool UI::allows_shortcut(int32_t keycode)
    {
        if (keyboard.get_mapping(keycode).type != KeyType::NONE)
            return false;

        UIElement* front = state->get_front(std::list<UIElement::Type>{UIElement::NOTICE, UIElement::QUICKSLOTCONFIG});
        return !front || front->get_type() != UIElement::QUICKSLOTCONFIG;
    }

    template <class T, typename...Args>
    Optional<T> UI::emplace(Args&&...args)
    {
        if (auto iter = state->pre_add(T::TYPE, T::TOGGLED, T::FOCUSED))
        {
            auto element = std::make_unique<T>(
                std::forward<Args>(args)...
                );
            element->set_type(T::TYPE);
            element->update_screen(Constants::viewwidth(), Constants::viewheight());
            (*iter).second = std::move(element);
        }
        return state->get(T::TYPE);
    }

    template <class T>
    Optional<T> UI::get_element()
    {
        UIElement::Type type = T::TYPE;
        UIElement* element = state->get(type);
        return static_cast<T*>(element);
    }
}
