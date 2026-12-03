#include "QuestActions.h"

#include "TypedField.h"

namespace jrc::quest_actions
{
    using game::TypedField;

    void start(int16_t qid, int32_t npcid) { TypedField::get().start_quest(qid, npcid); }
    void complete(int16_t qid, int32_t npcid, int16_t selection) { TypedField::get().complete_quest(qid, npcid, selection); }
    void forfeit(int16_t qid) { TypedField::get().forfeit_quest(qid); }
    void script(int16_t qid, int32_t npcid, bool) { TypedField::get().open_quest_dialogue(qid, npcid); }
}
