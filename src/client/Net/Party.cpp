#include "Party.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/GameplayPackets.h"
#endif

namespace jrc::party
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void create() { TypedField::get().create_party(); }
    void leave() { TypedField::get().leave_party(); }
    void invite(const std::string& name) { TypedField::get().invite_party(name); }
    void answer(int32_t party_id, const std::string&, bool accept) { TypedField::get().answer_party(party_id, accept); }
    void expel(int32_t cid) { TypedField::get().expel_party(cid); }
    void make_leader(int32_t cid) { TypedField::get().make_party_leader(cid); }
#else
    void create() { CreatePartyPacket().dispatch(); }
    void leave() { LeavePartyPacket().dispatch(); }
    void invite(const std::string& name) { InviteToPartyPacket(name).dispatch(); }
    void expel(int32_t cid) { ExpelFromPartyPacket(cid).dispatch(); }
    void make_leader(int32_t cid) { ChangePartyLeaderPacket(cid).dispatch(); }

    void answer(int32_t party_id, const std::string& inviter, bool accept)
    {
        if (accept)
            JoinPartyPacket(party_id).dispatch();
        else
            DenyPartyInvitePacket(inviter).dispatch();
    }
#endif
}
