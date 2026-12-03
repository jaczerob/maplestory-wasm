#pragma once
#include "session.pb.h"

#include <string>
#include <vector>

namespace test_support
{
    // Typed login commands the entry screens sent, in order, such as "channel 1" or "check Kitty".
    extern std::vector<std::string> login_commands;
    // Answers for the double's queries; the defaults allow creation and offer no creation options.
    extern bool login_can_create;
    extern const kitty_game_v1_CharacterCreationOptions* login_creation_options[2];
}
