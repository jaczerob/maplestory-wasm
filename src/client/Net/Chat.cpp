#include "Chat.h"

#include "TypedField.h"

namespace jrc::chat
{
    using game::TypedField;

    void say(const std::string& text) { TypedField::get().say(text); }
    void whisper(const std::string& target, const std::string& text) { TypedField::get().whisper(target, text); }
    void find(const std::string& name) { TypedField::get().find_character(name); }
    void party(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_PARTY); }
    void buddy(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_BUDDY); }
    void guild(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_GUILD); }
    void alliance(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_ALLIANCE); }
    void spouse(const std::string& text) { TypedField::get().say(text, kitty_game_v1_ChatChannel_CHAT_CHANNEL_SPOUSE); }
    void express(int32_t expression) { TypedField::get().express(expression); }
}
