#pragma once
#include <cstdint>
#include <string>

namespace jrc::npc_talk
{
    // Each call answers the open NPC conversation, which the typed field identifies.
    void talk(int32_t oid);
    void advance(bool forward);
    void answer(bool accepted);
    void select(int32_t option);
    void number(int32_t value);
    void text(const std::string& reply);
    void cancel();
}
