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

    void TypedDialogue::sent(uint64_t request, bool cancel)
    {
        reply_ = request;
        cancel_ = cancel;
    }

    TypedDialogue::Rejection TypedDialogue::rejected(uint64_t request)
    {
        if (!request || request != reply_ || !id()) return Rejection::None;
        if (cancel_) {
            reset();
            return Rejection::Close;
        }
        reply_ = 0;
        return Rejection::Show;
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
