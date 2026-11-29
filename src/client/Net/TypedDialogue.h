#pragma once
#ifdef KITTY_TYPED_GAME
#include "SocialState.h"
#include "interaction.pb.h"

#include <cstdint>

namespace jrc::game
{
    // The server-held NPC conversation: its open page and the reply awaiting an answer.
    // A rejected reply leaves the page open on the server, so the client shows it again.
    class TypedDialogue
    {
    public:
        // What a rejection means for the open page.
        enum class Rejection { None, Show, Close };

        // Holds prompt as the open page, which answers any pending reply; false when it could not be copied.
        bool open(const kitty_game_v1_DialoguePrompt& prompt);
        // Records request as the reply sent for the open page; cancel marks End Chat.
        void sent(uint64_t request, bool cancel);
        // Show when request was the pending reply. Close when it was End Chat: the server only refuses a fitting
        // Cancel after it lost the conversation, so the page is dropped instead of shown forever.
        Rejection rejected(uint64_t request);
        // True when id was the open conversation, which is then dropped.
        bool close(uint64_t id);
        void reset();

        const kitty_game_v1_DialoguePrompt& prompt() const { return prompt_.get(); }
        // Zero while no conversation is open.
        uint64_t id() const { return prompt().dialogue_id; }
        uint64_t step() const { return prompt().step_revision; }
        // The open page is an appearance style menu, so a selection answers SelectDialogueStyle.
        bool style() const { return prompt().which_kind == kitty_game_v1_DialoguePrompt_appearance_style_tag; }

    private:
        OwnedMessage<kitty_game_v1_DialoguePrompt> prompt_{kitty_game_v1_DialoguePrompt_fields};
        uint64_t reply_ = 0;
        bool cancel_ = false;
    };
}
#endif
