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
    void party(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_PARTY); }
    void buddy(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_BUDDY); }
    void guild(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_GUILD); }
    void alliance(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_ALLIANCE); }
    void spouse(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_SPOUSE); }
    void express(int32_t expression) { TypedField::get().express(expression); }
#else
    void say(const std::string& text) { GeneralChatPacket(text, true).dispatch(); }
    void whisper(const std::string& target, const std::string& text) { WhisperPacket(target, text).dispatch(); }
    void party(const std::string& text) { MultiChatPacket(MultiChatPacket::PARTY, {}, text).dispatch(); }
    void buddy(const std::string& text) { MultiChatPacket(MultiChatPacket::BUDDY, {}, text).dispatch(); }
    void guild(const std::string& text) { MultiChatPacket(MultiChatPacket::GUILD, {}, text).dispatch(); }
    void alliance(const std::string& text) { MultiChatPacket(MultiChatPacket::ALLIANCE, {}, text).dispatch(); }
    void express(int32_t) {}
#endif
}
