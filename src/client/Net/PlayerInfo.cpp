#include "PlayerInfo.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../Character/Job.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"
#include "../IO/UITypes/UIPlayerMenu.h"
#include "../IO/UITypes/UIStatusBar.h"
#endif

namespace jrc::player_info
{
#ifdef KITTY_TYPED_GAME
    bool request(int32_t character_id) { return game::TypedField::get().request_character_info(character_id); }
    bool give_fame(int32_t character_id, bool raise) { return game::TypedField::get().give_fame(character_id, raise); }

    std::string fame_text(const kitty_game_v1_FameResult& result)
    {
        switch (result.outcome) {
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_ACCEPTED:
            return std::string(result.raise ? "You raised" : "You dropped") + " their fame to " +
                std::to_string(result.fame) + ".";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_ABSENT:
            return "That character is no longer here.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_INVALID_TARGET:
            return "You cannot give fame to yourself.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_LEVEL_TOO_LOW:
            return "You must be level 15 to give fame.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_TODAY:
            return "You can give fame once a day.";
        case kitty_game_v1_FameOutcome_FAME_OUTCOME_NOT_THIS_MONTH:
            return "You can give this character fame once a month.";
        default:
            return "Fame is unavailable right now.";
        }
    }

    std::string summary(const kitty_game_v1_CharacterInfo& info)
    {
        const auto job = Job(static_cast<uint16_t>(info.job_id)).get_name();
        std::string text = "Level " + std::to_string(info.level) + (job.empty() ? "" : " " + job) +
            "\nFame " + std::to_string(info.fame);
        if (info.guild_name && *info.guild_name) text += "\nGuild " + std::string(info.guild_name);
        if (info.alliance_name && *info.alliance_name) text += "\nAlliance " + std::string(info.alliance_name);
        return text;
    }
#else
    bool request(int32_t) { return false; }
    bool give_fame(int32_t, bool) { return false; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    bool TypedField::request_character_info(int32_t character_id)
    {
        if (!active_ || character_id <= 0) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_request_character_info_tag;
        cmd.body.request_character_info.character_id = character_id;
        info_ = send(cmd);
        return info_ != 0;
    }

    bool TypedField::give_fame(int32_t character_id, bool raise)
    {
        if (!active_ || fame_ || character_id <= 0 || character_id == owner_) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_give_fame_tag;
        cmd.body.give_fame.character_id = character_id;
        cmd.body.give_fame.raise = raise;
        fame_ = send(cmd);
        return fame_ != 0;
    }

    // A found profile opens the summary; a refusal prints a red status line.
    void TypedField::character_info(const kitty_game_v1_CharacterInfoResult& result)
    {
        info_ = 0;
        if (result.outcome == kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_FOUND && result.has_info) {
            const auto& info = result.info;
            UI::get().emplace<UIOk>(player_info::summary(info), [] {}, info.name ? info.name : "Character");
            return;
        }
        const char* text = result.outcome == kitty_game_v1_CharacterInfoOutcome_CHARACTER_INFO_OUTCOME_ABSENT ?
            "That character is no longer here." : "Character info is unavailable right now.";
        if (auto statusbar = UI::get().get_element<UIStatusbar>()) statusbar->send_chatline(text, UIChatbar::RED);
    }

    // Shows the outcome in the open player menu and as a status line, red for a refusal.
    void TypedField::fame_result(const kitty_game_v1_FameResult& result)
    {
        fame_ = 0;
        const auto text = player_info::fame_text(result);
        if (auto menu = UI::get().get_element<UIPlayerMenu>()) menu->fame_answered(text);
        const bool accepted = result.outcome == kitty_game_v1_FameOutcome_FAME_OUTCOME_ACCEPTED;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline(text, accepted ? UIChatbar::WHITE : UIChatbar::RED);
    }
}
#endif
