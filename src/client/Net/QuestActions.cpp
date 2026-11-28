#include "QuestActions.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/QuestPackets.h"
#endif

namespace jrc::quest_actions
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void start(int16_t qid, int32_t npcid) { TypedField::get().start_quest(qid, npcid); }
    void complete(int16_t qid, int32_t npcid, int16_t selection) { TypedField::get().complete_quest(qid, npcid, selection); }
    void forfeit(int16_t qid) { TypedField::get().forfeit_quest(qid); }
    void script(int16_t qid, int32_t npcid, bool) { TypedField::get().open_quest_dialogue(qid, npcid); }
#else
    void start(int16_t qid, int32_t npcid) { StartQuestPacket(qid, npcid).dispatch(); }
    void complete(int16_t qid, int32_t npcid, int16_t selection) { CompleteQuestPacket(qid, npcid, selection).dispatch(); }
    void forfeit(int16_t qid) { ForfeitQuestPacket(qid).dispatch(); }

    void script(int16_t qid, int32_t npcid, bool start)
    {
        if (start)
            ScriptedStartQuestPacket(qid, npcid).dispatch();
        else
            ScriptedCompleteQuestPacket(qid, npcid).dispatch();
    }
#endif
}
