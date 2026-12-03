#include "typed_login_double.h"

#include "client/Net/TypedLogin.h"

namespace test_support
{
    std::vector<std::string> login_commands;
    bool login_can_create = true;
    const kitty_game_v1_CharacterCreationOptions* login_creation_options[2] = {};
}

// The entry screens' typed login seam, recorded instead of sent over a browser socket.
namespace jrc::game
{
    using test_support::login_commands;

    // No socket: nothing the double records is ever sent.
    BrowserConnection::BrowserConnection() : session_([](const uint8_t*, size_t) { return false; }) {}
    BrowserConnection::~BrowserConnection() = default;

    TypedLogin& TypedLogin::get()
    {
        static TypedLogin login;
        return login;
    }

    void TypedLogin::login(const std::string& account, const std::string&) { login_commands.push_back("login " + account); }
    void TypedLogin::select_channel(uint8_t channel) { login_commands.push_back("channel " + std::to_string(channel)); }
    void TypedLogin::select_character(int32_t id, std::string code)
    {
        login_commands.push_back("select " + std::to_string(id) + (code.empty() ? "" : " " + code));
    }
    void TypedLogin::register_code(int32_t id, std::string code)
    {
        login_commands.push_back("register " + std::to_string(id) + " " + code);
    }
    void TypedLogin::delete_character(int32_t id, std::string code)
    {
        login_commands.push_back("delete " + std::to_string(id) + " " + code);
    }
    void TypedLogin::check_name(std::string name) { login_commands.push_back("check " + name); }
    void TypedLogin::create_character(kitty_game_v1_CreateCharacter character)
    {
        login_commands.push_back(std::string("create ") + (character.name ? character.name : ""));
    }
    const kitty_game_v1_CharacterCreationOptions* TypedLogin::creation_options(bool female) const
    {
        return test_support::login_creation_options[female];
    }
    bool TypedLogin::can_create() const { return test_support::login_can_create; }
    void TypedLogin::leave() { login_commands.push_back("leave"); }
}
