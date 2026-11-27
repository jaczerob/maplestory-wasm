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
#include "QuickslotModel.h"
#include "UIStyle.h"

#include "../../Character/Inventory/Inventory.h"
#include "../../Data/ItemData.h"
#include "../../Data/SkillData.h"
#include "../UITypes/UIKeyConfig.h"

#include <algorithm>

namespace jrc
{
    std::optional<UIIcons::Glyph> binding_glyph(Keyboard::Mapping mapping)
    {
        using Glyph = UIIcons::Glyph;
        if (mapping.type == KeyType::FACE) return Glyph::FACE;
        if (mapping.type != KeyType::ACTION && mapping.type != KeyType::MENU) return std::nullopt;
        switch (mapping.action)
        {
        case KeyAction::ATTACK: return Glyph::SWORD;
        case KeyAction::JUMP: return Glyph::JUMP;
        case KeyAction::PICKUP: return Glyph::PICKUP;
        case KeyAction::SIT: return Glyph::SIT;
        case KeyAction::NPCCHAT: case KeyAction::MESSAGE: case KeyAction::CHATALL: case KeyAction::WHISPER:
        case KeyAction::CHATPT: case KeyAction::CHATBUDDY: case KeyAction::CHATWINDOW: case KeyAction::CHATGUILD:
        case KeyAction::CHATSPOUSE: case KeyAction::CHATALLIANCE: case KeyAction::CHATSQUAD:
            return Glyph::TALK;
        case KeyAction::EQUIPS: return Glyph::EQUIPMENT;
        case KeyAction::INVENTORY: return Glyph::INVENTORY;
        case KeyAction::CHARSTATS: return Glyph::CHARACTER;
        case KeyAction::SKILLBOOK: return Glyph::SKILLS;
        case KeyAction::WORLDMAP: case KeyAction::MINIMAP: return Glyph::WORLD_MAP;
        case KeyAction::QUESTLOG: return Glyph::QUESTS;
        case KeyAction::KEYCONFIG: return Glyph::KEY_CONFIG;
        case KeyAction::TOGGLEQS: return Glyph::QUICK_SLOTS;
        case KeyAction::BUDDYLIST: case KeyAction::PARTY: case KeyAction::GUILD: case KeyAction::PARTYSEARCH:
        case KeyAction::FAMILY:
            return Glyph::PARTY;
        case KeyAction::CASHSHOP: return Glyph::CASH_SHOP;
        case KeyAction::MTS: return Glyph::TRADE;
        default: return Glyph::MENU;
        }
    }

    QuickslotModel::QuickslotModel(const Keyboard& in_keyboard, const Inventory* in_inventory, Cooldown cooldown)
        : keyboard(in_keyboard), inventory(in_inventory), skill_cooldown(std::move(cooldown))
    {
        update();
    }

    void QuickslotModel::update()
    {
        const auto& keys = keyboard.get_quickslots();
        slots.resize(keys.size());
        for (size_t slot = 0; slot < keys.size(); ++slot)
        {
            auto& entry = slots[slot];
            const auto mapping = keyboard.get_maple_mapping(keys[slot]);
            if (entry.key == keys[slot] && entry.mapping == mapping) continue;
            if (entry.key != keys[slot])
                entry.label = {Text::A11B, Text::LEFT, Text::WHITE, Keyboard::display_name(keys[slot])};
            entry.key = keys[slot];
            entry.mapping = mapping;
            entry.icon.reset();
            entry.icon_loaded = false;
        }
        for (const auto& entry : slots)
        {
            if (entry.mapping.type != KeyType::SKILL) continue;
            const auto remaining = std::max(0, skill_cooldown ? skill_cooldown(entry.mapping.action) : 0);
            if (remaining > 0)
                cooldown_totals[entry.mapping.action] = std::max(cooldown_totals[entry.mapping.action], remaining);
            else
                cooldown_totals.erase(entry.mapping.action);
        }
    }

    size_t QuickslotModel::size() const
    {
        return slots.size();
    }

    uint8_t QuickslotModel::key(size_t slot) const
    {
        return slot < slots.size() ? slots[slot].key : 0;
    }

    const Text& QuickslotModel::key_label(size_t slot) const
    {
        static const Text none;
        return slot < slots.size() ? slots[slot].label : none;
    }

    Keyboard::Mapping QuickslotModel::mapping(size_t slot) const
    {
        return slot < slots.size() ? slots[slot].mapping : Keyboard::Mapping();
    }

    const Icon* QuickslotModel::icon(size_t slot) const
    {
        if (slot >= slots.size()) return nullptr;
        const auto& entry = slots[slot];
        if (entry.icon_loaded) return entry.icon.get();
        entry.icon_loaded = true;

        const auto mapping = entry.mapping;
        Texture texture;
        if (mapping.type == KeyType::SKILL && mapping.action > 0)
            texture = SkillData::get(mapping.action).get_icon(SkillData::NORMAL);
        else if (mapping.type == KeyType::ITEM && mapping.action > 0)
        {
            if (const auto& item = ItemData::get(mapping.action)) texture = item.get_icon(false);
        }
        if (texture.is_valid())
            entry.icon = std::make_unique<Icon>(std::make_unique<Icon::NullType>(), texture, -1);
        return entry.icon.get();
    }

    int32_t QuickslotModel::count(size_t slot) const
    {
        const auto binding = mapping(slot);
        if (binding.type != KeyType::ITEM) return -1;
        return inventory ? inventory->count_items(binding.action) : 0;
    }

    int32_t QuickslotModel::cooldown(size_t slot) const
    {
        const auto binding = mapping(slot);
        if (binding.type != KeyType::SKILL || !skill_cooldown) return 0;
        return std::max(0, skill_cooldown(binding.action));
    }

    float QuickslotModel::cooldown_fraction(size_t slot) const
    {
        const auto remaining = cooldown(slot);
        if (remaining <= 0) return 0.0f;
        const auto total = cooldown_totals.find(mapping(slot).action);
        const auto full = total == cooldown_totals.end() ? remaining : std::max(total->second, remaining);
        return static_cast<float>(remaining) / full;
    }

    bool QuickslotModel::usable(size_t slot) const
    {
        const auto binding = mapping(slot);
        switch (binding.type)
        {
        case KeyType::ITEM:
            return binding.action > 0 && InventoryType::by_item_id(binding.action) == InventoryType::USE &&
                count(slot) > 0;
        case KeyType::SKILL:
            return binding.action > 0 && cooldown(slot) == 0;
        case KeyType::ACTION:
        case KeyType::FACE:
        case KeyType::MENU:
            return true;
        default:
            return false;
        }
    }

    bool QuickslotModel::activate(size_t slot, const Send& send) const
    {
        if (!usable(slot)) return false;
        const auto binding = mapping(slot);
        if (send(binding.type, binding.action, true) && binding.type == KeyType::ACTION)
            send(binding.type, binding.action, false);
        return true;
    }

    bool QuickslotModel::bind(size_t slot, Keyboard::Mapping dropped) const
    {
        if (slot >= slots.size() || (dropped.type != KeyType::SKILL && dropped.type != KeyType::ITEM)) return false;
        UIKeyConfig::assign_quickslot_mapping(slots[slot].key, dropped);
        return true;
    }

    void QuickslotPager::refresh(const QuickslotModel& model, size_t size, const std::vector<int>& excluded)
    {
        page_size = std::max<size_t>(1, size);
        order.clear();
        size_t index = first;
        for (size_t slot = 0; slot < model.size(); ++slot)
        {
            if (std::count(excluded.begin(), excluded.end(), static_cast<int>(slot))) continue;
            if (first_key && model.key(slot) == *first_key) index = order.size();
            order.push_back(static_cast<int>(slot));
        }
        first = std::min(index, order.empty() ? 0 : order.size() - 1) / page_size * page_size;
        first_key.reset();
        if (!order.empty()) first_key = model.key(order[first]);
    }

    int QuickslotPager::slot_at(size_t cell) const
    {
        const size_t index = first + cell;
        return cell < page_size && index < order.size() ? order[index] : -1;
    }

    void QuickslotPager::step(const QuickslotModel& model, int direction)
    {
        if (order.empty()) return;
        const auto pages = static_cast<int>((order.size() + page_size - 1) / page_size);
        const int page = (static_cast<int>(first / page_size) + direction % pages + pages) % pages;
        first = static_cast<size_t>(page) * page_size;
        first_key = model.key(order[first]);
    }

    bool QuickslotPager::paged() const
    {
        return order.size() > page_size;
    }

    size_t QuickslotPager::page() const
    {
        return first / page_size;
    }

    size_t QuickslotPager::page_count() const
    {
        return std::max<size_t>(1, (order.size() + page_size - 1) / page_size);
    }

    void QuickslotPager::draw_dots(const Rectangle<int16_t>& strip, int16_t size) const
    {
        constexpr Color IDLE_DOT{0xFFFFFFB3u};
        const auto count = static_cast<int>(page_count());
        int left = (strip.l() + strip.r() - (2 * count - 1) * size) / 2;
        for (int page = 0; page < count; ++page, left += 2 * size)
        {
            const Rectangle<int16_t> dot(static_cast<int16_t>(left), static_cast<int16_t>(left + size), strip.t(),
                static_cast<int16_t>(strip.t() + size));
            UIStyle::draw_circle({dot.getlt() + Point<int16_t>(1, 1), dot.getrb() + Point<int16_t>(1, 1)}, UIStyle::SHADOW);
            UIStyle::draw_circle(dot, static_cast<size_t>(page) == this->page() ? UIStyle::ORANGE : IDLE_DOT);
        }
    }
}
