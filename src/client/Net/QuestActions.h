#pragma once
#include <cstdint>

namespace jrc::quest_actions
{
    // The server checks requirements; results arrive as quest record updates or a refusal.
    void start(int16_t qid, int32_t npcid);
    // `selection` indexes the eligible selectable rewards; -1 when the quest offers no choice.
    void complete(int16_t qid, int32_t npcid, int16_t selection = -1);
    void forfeit(int16_t qid);
    // Runs the quest's server script; `start` picks the v83 start or completion packet.
    void script(int16_t qid, int32_t npcid, bool start);
}
