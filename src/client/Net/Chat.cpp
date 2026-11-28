#include "Chat.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/MessagingPackets.h"
#endif

namespace jrc::chat
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void say(const std::string& text) { TypedField::get().say(text); }
    void whisper(const std::string& target, const std::string& text) { TypedField::get().whisper(target, text); }
    void express(int32_t expression) { TypedField::get().express(expression); }
#else
    void say(const std::string& text) { GeneralChatPacket(text, true).dispatch(); }
    void whisper(const std::string& target, const std::string& text) { WhisperPacket(target, text).dispatch(); }
    void express(int32_t) {}
#endif
}
