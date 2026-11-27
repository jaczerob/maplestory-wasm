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
#include "Icon.h"
#include "UIIcons.h"

#include "../../Graphics/Text.h"

#include "../Keyboard.h"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace jrc
{
    class Inventory;

    // Our glyph for an action, menu, or emote binding; none for skills, items, and empty keys.
    std::optional<UIIcons::Glyph> binding_glyph(Keyboard::Mapping mapping);

    // Saved quickslot bindings with icons, counts, cooldowns, usability, and potion choice.
    class QuickslotModel
    {
    public:
        using Cooldown = std::function<int32_t(int32_t)>;
        using Send = std::function<bool(KeyType::Id, int32_t, bool)>;

        QuickslotModel(const Keyboard& keyboard, const Inventory* inventory, Cooldown cooldown);

        // Reload slots whose key or binding changed and track cooldown lengths.
        void update();

        size_t size() const;
        uint8_t key(size_t slot) const;
        // The key's display name for key chips; empty when unbound or out of range.
        const Text& key_label(size_t slot) const;
        Keyboard::Mapping mapping(size_t slot) const;
        // Skill or item artwork, loaded on first use; null otherwise (action bindings draw binding_glyph).
        const Icon* icon(size_t slot) const;
        // Held items for item bindings, otherwise -1.
        int32_t count(size_t slot) const;
        // Remaining skill cooldown in seconds.
        int32_t cooldown(size_t slot) const;
        // Remaining share (0..1] of the longest cooldown seen for the slot's skill, 0 when ready.
        float cooldown_fraction(size_t slot) const;
        bool usable(size_t slot) const;
        // Sends one press, plus a release for actions. False when the slot is unusable.
        bool activate(size_t slot, const Send& send) const;
        // Binds a dropped skill or item to the slot's key. False for other drops.
        bool bind(size_t slot, Keyboard::Mapping dropped) const;

    private:
        struct Slot
        {
            uint8_t key = 0;
            Text label;
            Keyboard::Mapping mapping;
            mutable std::unique_ptr<Icon> icon;
            mutable bool icon_loaded = false;
        };

        const Keyboard& keyboard;
        const Inventory* inventory;
        Cooldown skill_cooldown;
        std::vector<Slot> slots;
        // Longest remaining cooldown seen per skill, the sweep's full turn.
        std::unordered_map<int32_t, int32_t> cooldown_totals;
    };

    // Fixed-size pages over quickslots that keep their first binding through rebinding.
    class QuickslotPager
    {
    public:
        // Rebuild the page order, leaving out excluded slots (for example, the touch item row).
        void refresh(const QuickslotModel& model, size_t page_size, const std::vector<int>& excluded = {});
        // Quickslot shown in a page cell, or -1.
        int slot_at(size_t cell) const;
        // Move one page forward or back, wrapping around.
        void step(const QuickslotModel& model, int direction);
        bool paged() const;
        // Zero-based current page and the number of pages.
        size_t page() const;
        size_t page_count() const;
        // One dot per page, centred across strip from its top; the current page is ORANGE.
        void draw_dots(const Rectangle<int16_t>& strip, int16_t size) const;

    private:
        std::vector<int> order;
        size_t first = 0;
        size_t page_size = 1;
        std::optional<uint8_t> first_key;
    };
}
