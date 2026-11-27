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
#include "Keyboard.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <iterator>


namespace jrc
{
    namespace
    {
        Keyboard::Mapping make_text_char_mapping(char ch)
        {
            return { KeyType::NUMBER, static_cast<unsigned char>(ch) };
        }

        // Right Ctrl, Shift, and Alt as their left keys.
        uint8_t left_modifier(uint8_t key)
        {
            switch (key)
            {
            case 85: return 29;
            case 86: return 42;
            case 87: return 56;
            default: return key;
            }
        }
    }

    constexpr int32_t Keytable[90] =
    {
        0, 0,
        GLFW_KEY_1, GLFW_KEY_2, GLFW_KEY_3, GLFW_KEY_4, GLFW_KEY_5, GLFW_KEY_6, GLFW_KEY_7, GLFW_KEY_8, GLFW_KEY_9, GLFW_KEY_0, GLFW_KEY_MINUS, GLFW_KEY_EQUAL,
        0, 0,
        GLFW_KEY_Q, GLFW_KEY_W, GLFW_KEY_E, GLFW_KEY_R, GLFW_KEY_T, GLFW_KEY_Y, GLFW_KEY_U, GLFW_KEY_I, GLFW_KEY_O, GLFW_KEY_P, GLFW_KEY_LEFT_BRACKET, GLFW_KEY_RIGHT_BRACKET,
        0,
        GLFW_KEY_LEFT_CONTROL, GLFW_KEY_A, GLFW_KEY_S, GLFW_KEY_D, GLFW_KEY_F, GLFW_KEY_G, GLFW_KEY_H, GLFW_KEY_J, GLFW_KEY_K, GLFW_KEY_L, GLFW_KEY_SEMICOLON, GLFW_KEY_APOSTROPHE, GLFW_KEY_GRAVE_ACCENT, GLFW_KEY_LEFT_SHIFT, GLFW_KEY_BACKSLASH, GLFW_KEY_Z, GLFW_KEY_X, GLFW_KEY_C, GLFW_KEY_V, GLFW_KEY_B, GLFW_KEY_N, GLFW_KEY_M, GLFW_KEY_COMMA, GLFW_KEY_PERIOD,
        0, 0, 0,
        GLFW_KEY_LEFT_ALT, GLFW_KEY_SPACE,
        0,
        GLFW_KEY_F1, GLFW_KEY_F2, GLFW_KEY_F3, GLFW_KEY_F4, GLFW_KEY_F5, GLFW_KEY_F6, GLFW_KEY_F7, GLFW_KEY_F8, GLFW_KEY_F9, GLFW_KEY_F10, GLFW_KEY_F11, GLFW_KEY_F12, GLFW_KEY_HOME,
        0,
        GLFW_KEY_PAGE_UP,
        0, 0, 0, 0, 0,
        GLFW_KEY_END,
        0,
        GLFW_KEY_PAGE_DOWN, GLFW_KEY_INSERT, GLFW_KEY_DELETE, GLFW_KEY_ESCAPE, GLFW_KEY_RIGHT_CONTROL, GLFW_KEY_RIGHT_SHIFT, GLFW_KEY_RIGHT_ALT, GLFW_KEY_SCROLL_LOCK
    };

    Keyboard::Keyboard()
    {
        keymap[GLFW_KEY_LEFT]  = { KeyType::ACTION, KeyAction::LEFT  };
        keymap[GLFW_KEY_RIGHT] = { KeyType::ACTION, KeyAction::RIGHT };
        keymap[GLFW_KEY_UP]    = { KeyType::ACTION, KeyAction::UP    };
        keymap[GLFW_KEY_DOWN]  = { KeyType::ACTION, KeyAction::DOWN  };
        keymap[GLFW_KEY_ENTER] = { KeyType::ACTION, KeyAction::RETURN };
        keymap[GLFW_KEY_KP_ENTER] = { KeyType::ACTION, KeyAction::RETURN };
        // Fallback defaults until keymap packet arrives.
        keymap[GLFW_KEY_Z]     = { KeyType::ACTION, KeyAction::PICKUP };

        textactions[GLFW_KEY_BACKSPACE] = KeyAction::BACK;
        textactions[GLFW_KEY_ENTER]     = KeyAction::RETURN;
        textactions[GLFW_KEY_SPACE]     = KeyAction::SPACE;
        textactions[GLFW_KEY_TAB]       = KeyAction::TAB;
    }

    int32_t Keyboard::shiftcode() const
    {
        return GLFW_KEY_LEFT_SHIFT;
    }

    int32_t Keyboard::ctrlcode() const
    {
        return GLFW_KEY_LEFT_CONTROL;
    }

    KeyAction::Id Keyboard::get_ctrl_action(int32_t keycode) const
    {
        switch (keycode)
        {
        case GLFW_KEY_C:
            return KeyAction::COPY;
        case GLFW_KEY_V:
            return KeyAction::PASTE;
        default:
            return KeyAction::NOACTION;
        }
    }

    bool Keyboard::is_bindable_key(uint8_t key)
    {
        return key < std::size(Keytable) && Keytable[key] != 0;
    }

    std::string Keyboard::display_name(uint8_t key)
    {
        key = left_modifier(key);
        if (!is_bindable_key(key)) return {};

        const int32_t code = Keytable[key];
        if (code >= GLFW_KEY_0 && code <= GLFW_KEY_9) return std::string(1, static_cast<char>(code));
        if (code >= GLFW_KEY_A && code <= GLFW_KEY_Z) return std::string(1, static_cast<char>(code));
        if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F12) return "F" + std::to_string(code - GLFW_KEY_F1 + 1);

        switch (code)
        {
        case GLFW_KEY_MINUS: return "-";
        case GLFW_KEY_EQUAL: return "=";
        case GLFW_KEY_LEFT_BRACKET: return "[";
        case GLFW_KEY_RIGHT_BRACKET: return "]";
        case GLFW_KEY_SEMICOLON: return ";";
        case GLFW_KEY_APOSTROPHE: return "'";
        case GLFW_KEY_GRAVE_ACCENT: return "`";
        case GLFW_KEY_BACKSLASH: return "\\";
        case GLFW_KEY_COMMA: return ",";
        case GLFW_KEY_PERIOD: return ".";
        case GLFW_KEY_LEFT_CONTROL:
        case GLFW_KEY_RIGHT_CONTROL: return "Ctrl";
        case GLFW_KEY_LEFT_SHIFT:
        case GLFW_KEY_RIGHT_SHIFT: return "Shift";
        case GLFW_KEY_LEFT_ALT:
        case GLFW_KEY_RIGHT_ALT: return "Alt";
        case GLFW_KEY_SPACE: return "Spc";
        case GLFW_KEY_HOME: return "Home";
        case GLFW_KEY_PAGE_UP: return "PgUp";
        case GLFW_KEY_END: return "End";
        case GLFW_KEY_PAGE_DOWN: return "PgDn";
        case GLFW_KEY_INSERT: return "Ins";
        case GLFW_KEY_DELETE: return "Del";
        case GLFW_KEY_ESCAPE: return "Esc";
        case GLFW_KEY_SCROLL_LOCK: return "ScrLk";
        default: return {};
        }
    }

    void Keyboard::assign(uint8_t key, uint8_t tid, int32_t action)
    {
        if (!is_bindable_key(key))
            return;

        if (KeyType::Id type = KeyType::typebyid(tid))
        {
            Mapping mapping{ type, action };
            keymap[Keytable[key]] = mapping;
            maplekeys[key] = mapping;
        }
    }

    void Keyboard::remove(uint8_t key)
    {
        if (!is_bindable_key(key))
            return;

        Mapping mapping{};
        keymap[Keytable[key]] = mapping;
        maplekeys[key] = mapping;
    }

    std::map<int32_t, Keyboard::Mapping> Keyboard::get_maplekeys() const
    {
        return maplekeys;
    }

    Keyboard::Mapping Keyboard::get_maple_mapping(int32_t keycode) const
    {
        auto iter = maplekeys.find(keycode);
        if (iter == maplekeys.end())
        {
            return {};
        }

        return iter->second;
    }

    Keyboard::Mapping Keyboard::get_text_mapping(int32_t keycode, bool shift) const
    {
        if (textactions.count(keycode))
        {
            return { KeyType::ACTION, textactions.at(keycode) };
        }

        if (keycode >= GLFW_KEY_0 && keycode <= GLFW_KEY_9)
        {
            static constexpr char DIGITS[] = "0123456789";
            static constexpr char SHIFT_DIGITS[] = ")!@#$%^&*(";
            int32_t index = keycode - GLFW_KEY_0;
            return make_text_char_mapping(shift ? SHIFT_DIGITS[index] : DIGITS[index]);
        }

        if (keycode >= GLFW_KEY_A && keycode <= GLFW_KEY_Z)
        {
            return { KeyType::LETTER, keycode + (shift ? 0 : 32) };
        }

        switch (keycode)
        {
        case GLFW_KEY_GRAVE_ACCENT:
            return make_text_char_mapping(shift ? '~' : '`');
        case GLFW_KEY_MINUS:
            return make_text_char_mapping(shift ? '_' : '-');
        case GLFW_KEY_EQUAL:
            return make_text_char_mapping(shift ? '+' : '=');
        case GLFW_KEY_LEFT_BRACKET:
            return make_text_char_mapping(shift ? '{' : '[');
        case GLFW_KEY_RIGHT_BRACKET:
            return make_text_char_mapping(shift ? '}' : ']');
        case GLFW_KEY_BACKSLASH:
            return make_text_char_mapping(shift ? '|' : '\\');
        case GLFW_KEY_SEMICOLON:
            return make_text_char_mapping(shift ? ':' : ';');
        case GLFW_KEY_APOSTROPHE:
            return make_text_char_mapping(shift ? '"' : '\'');
        case GLFW_KEY_COMMA:
            return make_text_char_mapping(shift ? '<' : ',');
        case GLFW_KEY_PERIOD:
            return make_text_char_mapping(shift ? '>' : '.');
        case GLFW_KEY_SLASH:
            return make_text_char_mapping(shift ? '?' : '/');
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
        case GLFW_KEY_UP:
        case GLFW_KEY_DOWN:
        {
            auto iter = keymap.find(keycode);
            return iter != keymap.end() ? iter->second : Mapping{};
        }
        default:
            return {};
        }
    }

    Keyboard::Mapping Keyboard::get_mapping(int32_t keycode) const
    {
        auto iter = keymap.find(keycode);
        if (iter == keymap.end())
        {
            return {};
        }

        return iter->second;
    }

    std::optional<uint8_t> Keyboard::get_maple_key(int32_t glfw_key) const
    {
        for (uint8_t key = 0; key < std::size(Keytable); ++key)
        {
            if (Keytable[key] != 0 && Keytable[key] == glfw_key)
                return key;
        }

        return {};
    }

    const Keyboard::Quickslots& Keyboard::get_quickslots() const
    {
        return quickslots;
    }

    uint64_t Keyboard::get_quickslots_revision() const
    {
        return quickslots_revision;
    }

    bool Keyboard::get_quickslots_needs_save() const
    {
        return quickslots_needs_save;
    }

    bool Keyboard::set_quickslots(const Quickslots& keys)
    {
        if (keys.size() < MIN_QUICKSLOTS || keys.size() > MAX_QUICKSLOTS || quickslots == keys)
            return false;

        quickslots = keys;
        ++quickslots_revision;
        quickslots_needs_save = true;
        return true;
    }

    bool Keyboard::set_quickslots_from_server(const Quickslots& keys)
    {
        if (keys.size() < MIN_QUICKSLOTS || keys.size() > MAX_QUICKSLOTS)
            return false;

        const bool changed = quickslots != keys;
        quickslots = keys;
        quickslots_needs_save = false;
        return changed;
    }

    void Keyboard::acknowledge_quickslots(const Quickslots& keys)
    {
        if (keys.size() >= MIN_QUICKSLOTS && keys.size() <= MAX_QUICKSLOTS)
            quickslots_needs_save = quickslots != keys;
    }

    void Keyboard::place_quickslot_key(Quickslots& keys, size_t slot, uint8_t key)
    {
        if (slot >= keys.size())
            return;
        const uint8_t previous = keys[slot];
        key = left_modifier(key);
        std::replace(keys.begin(), keys.end(), key, previous);
        keys[slot] = key;
    }
}
