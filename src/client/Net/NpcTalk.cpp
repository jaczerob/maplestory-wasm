#include "NpcTalk.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/NpcInteractionPackets.h"
#endif

namespace jrc::npc_talk
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void talk(int32_t oid) { TypedField::get().talk(oid); }
    void advance(int8_t, bool forward) { TypedField::get().advance(forward); }
    void answer(int8_t, bool accepted) { TypedField::get().answer(accepted); }
    void select(int8_t, int32_t option) { TypedField::get().select(option); }
    void number(int8_t, int32_t value) { TypedField::get().number(value); }
    void text(const std::string& reply) { TypedField::get().text(reply); }
    void cancel(int8_t, bool) { TypedField::get().cancel_dialogue(); }
#else
    void talk(int32_t oid) { TalkToNPCPacket(oid).dispatch(); }
    void advance(int8_t type, bool forward) { NpcTalkMorePacket(type, forward ? 1 : 0).dispatch(); }
    void answer(int8_t type, bool accepted) { NpcTalkMorePacket(type, accepted ? 1 : 0).dispatch(); }
    void select(int8_t type, int32_t option) { NpcTalkMorePacket::selection(type, option).dispatch(); }
    void number(int8_t type, int32_t value) { NpcTalkMorePacket::selection(type, value).dispatch(); }
    void text(const std::string& reply) { NpcTalkMorePacket(reply).dispatch(); }

    void cancel(int8_t type, bool text_input)
    {
        if (text_input)
            NpcTalkMorePacket(std::string{}, -1).dispatch();
        else
            NpcTalkMorePacket::close(type).dispatch();
    }
#endif
}
