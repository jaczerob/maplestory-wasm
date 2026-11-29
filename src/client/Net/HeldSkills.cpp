#include "HeldSkills.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "../Gameplay/Stage.h"

namespace jrc::game
{
    // A key press opens one hold at a time; pressing an open continuous hold's key fires its due pulse.
    bool TypedField::hold(int32_t skill_id)
    {
        if (!active_ || portal_ || (!samples_.empty() && !flush())) return false;
        if (!hold_.skill) {
            ClientEnvelope cmd{};
            cmd.which_body = kitty_game_v1_ClientEnvelope_begin_held_skill_tag;
            cmd.body.begin_held_skill.skill_id = skill_id;
            if (const auto request = send(cmd)) hold_ = {skill_id, request};
            return false;
        }
        if (hold_.skill != skill_id || !hold_.nonce || hold_.released || hold_.wait || !held_skills::continuous(skill_id) ||
            attack_ || melee_)
            return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_begin_attack_tag;
        cmd.body.begin_attack.skill_id = skill_id;
        cmd.body.begin_attack.held_nonce = hold_.nonce;
        attack_ = send(cmd);
        hold_.wait = held_skills::PULSE_TICKS;
        return attack_ != 0;
    }

    // A key release ends the hold, or waits for the hold's nonce.
    void TypedField::release_hold(int32_t skill_id)
    {
        if (hold_.skill != skill_id || hold_.released) return;
        hold_.released = true;
        if (hold_.nonce) send_release();
    }

    int32_t TypedField::pulse_due()
    {
        if (!hold_.nonce || hold_.released || !held_skills::continuous(hold_.skill)) return 0;
        if (hold_.wait) --hold_.wait;
        return hold_.wait || attack_ ? 0 : hold_.skill;
    }

    void TypedField::send_release()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_release_held_skill_tag;
        cmd.body.release_held_skill.skill_id = hold_.skill;
        cmd.body.release_held_skill.nonce = hold_.nonce;
        hold_.release = send(cmd);
        if (!hold_.release) hold_ = {};
    }

    // An accepted charge release plays the owner's attack pose; hits arrive as MobDamaged.
    void TypedField::held_result(uint64_t request, const kitty_game_v1_HeldSkillResult& result)
    {
        if (request && request == hold_.begin) {
            hold_.begin = 0;
            hold_.nonce = result.accepted ? result.nonce : 0;
            if (!hold_.nonce) hold_ = {};
            else if (hold_.released) send_release();
            return;
        }
        if (!request || request != hold_.release) return;
        const auto skill = hold_.skill;
        hold_ = {};
        if (result.accepted && !held_skills::continuous(skill)) Stage::get().get_combat().show_release(skill);
    }

    // The server picks the destination; an accepted teleport's MovementReset moves the player.
    void TypedField::teleport(int32_t skill_id, int32_t horizontal, int32_t vertical)
    {
        if (!active_ || portal_ || teleport_ || (!samples_.empty() && !flush())) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_use_skill_tag;
        cmd.body.use_skill.skill_id = skill_id;
        cmd.body.use_skill.has_teleport = true;
        cmd.body.use_skill.teleport = {horizontal, vertical};
        if ((teleport_ = send(cmd))) teleport_skill_ = skill_id;
    }

    // Presents the reset that answers the pending teleport like a v83 teleport; false for any other reset.
    bool TypedField::teleported(uint64_t request)
    {
        if (!request || request != teleport_) return false;
        Stage::get().get_combat().teleported(teleport_skill_, endpoint_);
        return true;
    }

    void TypedField::teleport_result(uint64_t request)
    {
        if (request && request == teleport_) teleport_ = 0; // v83 shows nothing for a refusal.
    }
}
#endif
