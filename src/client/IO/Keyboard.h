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
#include "KeyAction.h"
#include "KeyType.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace jrc
{
    class Keyboard
    {
    public:
        using Quickslots = std::vector<uint8_t>;
        static constexpr size_t MIN_QUICKSLOTS = 8;
        static constexpr size_t MAX_QUICKSLOTS = 24;
        inline static const Quickslots DEFAULT_QUICKSLOTS{ 42, 82, 71, 73, 29, 83, 79, 81, 67, 68, 69, 70 };

        struct Mapping
        {
            KeyType::Id type;
            int32_t action;

            Mapping()
                : type(KeyType::NONE), action(0) {}

            Mapping(KeyType::Id in_type, int32_t in_action)
                : type(in_type), action(in_action) {}

            bool operator==(const Mapping& other) const
            {
                return type == other.type && action == other.action;
            }

            bool operator!=(const Mapping& other) const
            {
                return !(*this == other);
            }
        };

        Keyboard();

        static bool is_bindable_key(uint8_t key);
        static std::string display_name(uint8_t key);
        void assign(uint8_t key, uint8_t type, int32_t action);
        void remove(uint8_t key);
        std::map<int32_t, Mapping> get_maplekeys() const;
        Mapping get_maple_mapping(int32_t keycode) const;

        int32_t shiftcode() const;
        int32_t ctrlcode() const;
        KeyAction::Id get_ctrl_action(int32_t keycode) const;
        Mapping get_mapping(int32_t keycode) const;
        Mapping get_text_mapping(int32_t keycode, bool shift) const;
        std::optional<uint8_t> get_maple_key(int32_t glfw_key) const;
        const Quickslots& get_quickslots() const;
        uint64_t get_quickslots_revision() const;
        bool get_quickslots_needs_save() const;
        bool set_quickslots(const Quickslots& keys);
        bool set_quickslots_from_server(const Quickslots& keys);
        void acknowledge_quickslots(const Quickslots& keys);
        // Puts key (right modifiers count as left) on keys[slot]; a slot already using it takes the slot's old key.
        static void place_quickslot_key(Quickslots& keys, size_t slot, uint8_t key);

    private:
        std::map<int32_t, Mapping> keymap;
        std::map<int32_t, Mapping> maplekeys;
        std::map<int32_t, KeyAction::Id> textactions;
        std::map<int32_t, bool> keystate;
        Quickslots quickslots = DEFAULT_QUICKSLOTS;
        uint64_t quickslots_revision = 0;
        bool quickslots_needs_save = false;
    };
}
