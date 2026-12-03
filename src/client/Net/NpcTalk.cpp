#include "NpcTalk.h"

#include "TypedField.h"

namespace jrc::npc_talk
{
    using game::TypedField;

    void talk(int32_t oid) { TypedField::get().talk(oid); }
    void advance(bool forward) { TypedField::get().advance(forward); }
    void answer(bool accepted) { TypedField::get().answer(accepted); }
    void select(int32_t option) { TypedField::get().select(option); }
    void number(int32_t value) { TypedField::get().number(value); }
    void text(const std::string& reply) { TypedField::get().text(reply); }
    void cancel() { TypedField::get().cancel_dialogue(); }
}
