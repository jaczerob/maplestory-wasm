#ifdef KITTY_TYPED_GAME
#include "TypedDialogue.h"

namespace jrc::game
{
    bool TypedDialogue::open(const kitty_game_v1_DialoguePrompt& prompt)
    {
        reply_ = 0;
        if (prompt_.assign(prompt)) return true;
        // A failed copy keeps the old page, whose identity would answer the wrong step.
        prompt_.reset();
        return false;
    }

    void TypedDialogue::sent(uint64_t request)
    {
        reply_ = request;
    }

    bool TypedDialogue::rejected(uint64_t request)
    {
        const bool pending = request && request == reply_ && id();
        if (pending) reply_ = 0;
        return pending;
    }

    bool TypedDialogue::close(uint64_t closed)
    {
        if (!closed || closed != id()) return false;
        reset();
        return true;
    }

    void TypedDialogue::reset()
    {
        prompt_.reset();
        reply_ = 0;
    }
}
#endif
