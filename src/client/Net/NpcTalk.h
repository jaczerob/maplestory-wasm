#pragma once
#include <cstdint>
#include <string>

namespace jrc::npc_talk
{
    // Each call answers the open NPC conversation. `type` is the v83 message type the
    // legacy wire echoes; the typed wire uses its held dialogue identity instead.
    void talk(int32_t oid);
    void advance(int8_t type, bool forward);
    void answer(int8_t type, bool accepted);
    void select(int8_t type, int32_t option);
    void number(int8_t type, int32_t value);
    void text(const std::string& reply);
    void cancel(int8_t type, bool text_input);
}
