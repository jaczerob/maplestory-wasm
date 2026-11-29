#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_chat_command.pb.h"
#endif

namespace jrc::gm_tools
{
    // The GM panel exists on the typed wire only; the v83 build never shows its Menu tile.
    // The lowest GM level whose '!' commands the server admits.
    inline constexpr int32_t MIN_LEVEL = 2;

    // A server GM command (channel/commands/gm2 and gm3): its name, arguments and level.
    struct Command { const char* name; const char* usage; int32_t level; };
    inline constexpr std::array<Command, 11> COMMANDS{{
        {"warp", "<map> [portal]", 2}, {"warpto", "<player>", 2}, {"level", "<1-200>", 2}, {"job", "<job id>", 2},
        {"hp", "<1 to max HP>", 2}, {"mp", "<0 to max MP>", 2}, {"stat", "<str|dex|int|luk> <4-32767>", 2},
        {"kick", "<player>", 2}, {"item", "<item id> [1-32767]", 3}, {"meso", "<amount>", 3},
        {"ban", "<player> [reason]", 3}}};
    // Notice audiences and styles in wire order, each one below its enum value.
    inline constexpr std::array<const char*, 3> SCOPES{"World", "Channel", "Map"};
    inline constexpr std::array<const char*, 7> STYLES{"Notice", "Popup", "Megaphone", "Super Megaphone", "Scrolling",
        "System", "World"};
    // A command line is at most 512 bytes; arguments leave room for the longest name and a space.
    inline constexpr size_t COMMAND_LIMIT = 512;
    inline constexpr size_t ARGUMENT_LIMIT = COMMAND_LIMIT - 7;
    inline constexpr size_t NOTICE_LIMIT = 4096;
    inline constexpr const char* UNSENT = "The command could not be sent.";

#ifdef KITTY_TYPED_GAME
    // The owner's GM level from the field snapshot; zero outside a field.
    int32_t level();
    // Sends RunAdminCommand "name arguments": the request sequence, zero when nothing was sent.
    uint64_t run(const std::string& name, const std::string& arguments);
    // Sends SendAdminChat for SCOPES and STYLES indices: the request sequence, zero when nothing was sent.
    uint64_t notice(size_t scope, size_t style, const std::string& text);
    // Player-facing text for a ChatCommandResult of a command, or of a notice.
    std::string result_text(kitty_game_v1_ChatCommandOutcome outcome, bool notice);
#else
    inline int32_t level() { return 0; }
#endif
    // Whether the GM panel is offered. Presentation only: the server authorizes every command.
    inline bool shown() { return level() >= MIN_LEVEL; }
}
