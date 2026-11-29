#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#ifdef KITTY_TYPED_GAME
#include "field_report.pb.h"
#endif

namespace jrc::report
{
    // Player reports exist on the typed wire only; the v83 build hides the player menu's Report entry.
#ifdef KITTY_TYPED_GAME
    inline constexpr bool SUPPORTED = true;
#else
    inline constexpr bool SUPPORTED = false;
#endif
    // Reason labels, indexed by the v83 report code.
    inline constexpr std::array<const char*, 6> REASONS{"Hacking", "Botting", "Scamming", "Fake GM", "Harassment",
        "Advertising"};
    // Description limit in bytes, as the wire allows.
    inline constexpr size_t TEXT_LIMIT = 4096;
    inline constexpr const char* UNSENT = "The report could not be sent.";

#ifdef KITTY_TYPED_GAME
    // Sends ReportPlayer: the request sequence, zero when nothing was sent. The server attaches recent map chat.
    uint64_t send(const std::string& name, uint32_t reason, const std::string& description);
    // Player-facing text for a ReportResult outcome.
    std::string result_text(kitty_game_v1_ReportOutcome outcome);
#endif
}
