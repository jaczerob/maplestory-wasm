#pragma once
#include <cstdint>
#include <string>

namespace jrc::party
{
    // Party commands; the server answers through the party roster, invite and status presentation.
    void create();
    void leave();
    void invite(const std::string& name);
    // Answers an invite: the typed wire names the party, the v83 decline names the inviter.
    void answer(int32_t party_id, const std::string& inviter, bool accept);
    void expel(int32_t cid);
    void make_leader(int32_t cid);
}
