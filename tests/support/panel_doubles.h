#pragma once

#include "client/Character/Look/EquipSlot.h"
#include "client/Graphics/Color.h"
#include "client/IO/Components/Textfield.h"
#include "client/IO/Keyboard.h"
#include "client/Template/Rectangle.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace jrc
{
    class Icon;
}

// Doubles for the asset-backed Character and Inventory panel tests: graphics,
// the UI singleton, packets, and the player. The UI state keeps real elements
// so prompts such as UIEnterNumber can be driven like in the client.
namespace test_support
{
    inline std::vector<std::vector<int8_t>> packets;
    inline uint64_t press_id = 0;
    // Tooltip requests as "item:<id>", "equip:<slot>", "text:<text>", or "clear".
    inline std::vector<std::string> tooltips;
    inline std::vector<jrc::Icon*> dragged;
    inline int cancelled_drags = 0;
    inline std::vector<jrc::KeyAction::Id> menus;
    inline int disables = 0;
    inline std::vector<std::string> rendered_text;
    inline std::vector<jrc::Rectangle<int16_t>> shapes;
    // Generated-texture draws (glyphs and shapes): texture id, bounds, and tint.
    struct TextureDraw
    {
        size_t id;
        jrc::Rectangle<int16_t> bounds;
        jrc::Color color;
    };
    inline std::vector<TextureDraw> texture_draws;
    // Player::equip_item calls as (inventory slot, equip slot).
    inline std::vector<std::pair<int16_t, jrc::Equipslot::Id>> equips;
    inline std::vector<std::pair<jrc::Keyboard::Mapping, bool>> bindings;
    inline jrc::Textfield* focused_field = nullptr;

    inline void reset_doubles()
    {
        packets.clear();
        tooltips.clear();
        dragged.clear();
        cancelled_drags = 0;
        menus.clear();
        disables = 0;
        rendered_text.clear();
        shapes.clear();
        texture_draws.clear();
        equips.clear();
        bindings.clear();
    }

    // Opcode of a recorded packet.
    inline uint16_t opcode(const std::vector<int8_t>& packet)
    {
        return static_cast<uint16_t>(static_cast<uint8_t>(packet.at(0)) | (static_cast<uint8_t>(packet.at(1)) << 8));
    }

    // Little-endian 16-bit field at an offset from the start of the packet.
    inline int16_t short_at(const std::vector<int8_t>& packet, size_t offset)
    {
        return static_cast<int16_t>(static_cast<uint8_t>(packet.at(offset)) | (static_cast<uint8_t>(packet.at(offset + 1)) << 8));
    }

    inline bool drawn(const std::string& text)
    {
        for (const auto& entry : rendered_text)
            if (entry == text) return true;
        return false;
    }
}
