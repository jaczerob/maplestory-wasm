#include "GmTools.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIGmTools.h"
#endif

namespace jrc::gm_tools
{
#ifdef KITTY_TYPED_GAME
    int32_t level() { return game::TypedField::get().gm_level(); }

    uint64_t run(const std::string& name, const std::string& arguments)
    {
        return game::TypedField::get().run_admin_command(arguments.empty() ? name : name + " " + arguments);
    }

    uint64_t notice(size_t scope, size_t style, const std::string& text)
    {
        if (scope >= SCOPES.size() || style >= STYLES.size()) return 0;
        return game::TypedField::get().send_admin_chat(static_cast<kitty_game_v1_AdminChatScope>(scope + 1),
            static_cast<kitty_game_v1_ServerMessageStyle>(style + 1), text);
    }

    std::string result_text(kitty_game_v1_ChatCommandOutcome outcome, bool notice)
    {
        switch (outcome) {
        case kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_COMPLETED:
            return notice ? "Notice sent." : "Command completed.";
        case kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_UNKNOWN:
            return "That command is not available at your GM level.";
        case kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_REFUSED:
            return notice ? "The notice was refused or reached no one." : "The command was refused. The chat shows why.";
        default:
            return notice ? "The notice failed." : "The command failed.";
        }
    }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    uint64_t TypedField::run_admin_command(const std::string& text)
    {
        if (text.empty() || text.size() > gm_tools::COMMAND_LIMIT) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_run_admin_command_tag;
        cmd.body.run_admin_command.text = const_cast<char*>(text.c_str());
        return send_admin(cmd, false);
    }

    uint64_t TypedField::send_admin_chat(kitty_game_v1_AdminChatScope scope, kitty_game_v1_ServerMessageStyle style,
        const std::string& text)
    {
        if (text.empty() || text.size() > gm_tools::NOTICE_LIMIT) return 0;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_send_admin_chat_tag;
        cmd.body.send_admin_chat.scope = scope;
        cmd.body.send_admin_chat.style = style;
        cmd.body.send_admin_chat.text = const_cast<char*>(text.c_str());
        return send_admin(cmd, true);
    }

    // One GM command at a time, only from a GM's field.
    uint64_t TypedField::send_admin(ClientEnvelope& cmd, bool notice)
    {
        if (!active_ || admin_ || gm_level_ < gm_tools::MIN_LEVEL) return 0;
        admin_ = send(cmd);
        admin_notice_ = notice;
        return admin_;
    }

    // The panel shows the outcome of its own command; replies arrive as server-message notices.
    void TypedField::admin_result(uint64_t request, kitty_game_v1_ChatCommandOutcome outcome)
    {
        if (!admin_ || request != admin_) return;
        admin_ = 0;
        const bool completed = outcome == kitty_game_v1_ChatCommandOutcome_CHAT_COMMAND_OUTCOME_COMPLETED;
        if (auto panel = UI::get().get_element<UIGmTools>()) panel->answered(gm_tools::result_text(outcome, admin_notice_), completed);
    }
}
#endif
