#include "Report.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIReport.h"
#include "../IO/UITypes/UIStatusBar.h"
#endif

namespace jrc::report
{
#ifdef KITTY_TYPED_GAME
    uint64_t send(const std::string& name, uint32_t reason, const std::string& description)
    {
        return game::TypedField::get().report_player(name, reason, description);
    }

    std::string result_text(kitty_game_v1_ReportOutcome outcome)
    {
        switch (outcome) {
        case kitty_game_v1_ReportOutcome_REPORT_OUTCOME_ACCEPTED:
            return "Your report was sent to staff. 300 mesos were charged.";
        case kitty_game_v1_ReportOutcome_REPORT_OUTCOME_QUOTA_EXHAUSTED:
            return "You have used all your reports for this session.";
        case kitty_game_v1_ReportOutcome_REPORT_OUTCOME_INSUFFICIENT_MESO:
            return "A report costs 300 mesos.";
        default:
            return "Reports are unavailable right now. Nothing was charged.";
        }
    }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    uint64_t TypedField::report_player(const std::string& name, uint32_t reason, const std::string& description)
    {
        if (!active_ || player_report_ || name.empty() || name.size() > 13 || reason >= report::REASONS.size() ||
            description.size() > report::TEXT_LIMIT)
            return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_report_player_tag;
        cmd.body.report_player.character_name = const_cast<char*>(name.c_str());
        cmd.body.report_player.reason = reason;
        cmd.body.report_player.description = const_cast<char*>(description.c_str());
        player_report_ = send(cmd);
        return player_report_;
    }

    // Shows the outcome in the open report window and as a status line, red for a refusal.
    void TypedField::report_result(uint64_t request, kitty_game_v1_ReportOutcome outcome)
    {
        if (!player_report_ || request != player_report_) return;
        player_report_ = 0;
        const auto text = report::result_text(outcome);
        const bool accepted = outcome == kitty_game_v1_ReportOutcome_REPORT_OUTCOME_ACCEPTED;
        if (auto window = UI::get().get_element<UIReport>()) window->answered(text, accepted);
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }
}
#endif
