#include "FieldActions.h"
#include "TypedField.h"

#include "../Gameplay/Stage.h"

// TypedField members of the D06 and D07 owner actions; the seams live in FieldActions.cpp.
namespace jrc::game
{
    bool TypedField::auto_assign_ap(const std::vector<field_actions::Grant>& grants)
    {
        std::vector<kitty_game_v1_AbilityPointGrant> wire;
        for (const auto& grant : grants)
            wire.push_back({field_actions::ability_stat(grant.stat), static_cast<uint32_t>(grant.amount)});
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_auto_assign_ability_points_tag;
        cmd.body.auto_assign_ability_points = {static_cast<pb_size_t>(wire.size()), wire.data()};
        points(cmd);
        return points_ != 0;
    }

    // Never retried: the owner skills delta or the next snapshot carries the outcome.
    void TypedField::cancel_buff(int32_t source)
    {
        if (!active_ || !source) return;
        ClientEnvelope cmd{};
        if (source > 0) {
            cmd.which_body = kitty_game_v1_ClientEnvelope_cancel_skill_buff_tag;
            cmd.body.cancel_skill_buff.skill_id = source;
        } else {
            cmd.which_body = kitty_game_v1_ClientEnvelope_cancel_item_buff_tag;
            cmd.body.cancel_item_buff.item_id = -source;
        }
        send(cmd);
    }

    void TypedField::set_item_effect(int32_t item_id)
    {
        if (!active_ || item_id < 0) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_set_item_effect_tag;
        cmd.body.set_item_effect.item_id = item_id;
        send(cmd);
    }

    // v83 SHOW_FOREIGN_EFFECT 10, CATCH_MONSTER_WITH_ITEM and SHOW_ITEM_EFFECT.
    bool TypedField::field_action_effect(const kitty_game_v1_ActorEffect& e)
    {
        auto& stage = Stage::get();
        switch (e.which_effect) {
        case kitty_game_v1_ActorEffect_hp_recovered_tag:
            if (e.actor_id != owner_)
                if (auto other = stage.get_character(e.actor_id)) other->show_heal(e.effect.hp_recovered.amount);
            return true;
        case kitty_game_v1_ActorEffect_monster_caught_tag:
            stage.show_character_effect(e.actor_id, CharEffect::CATCH_SUCCESS);
            return true;
        case kitty_game_v1_ActorEffect_item_effect_tag:
            if (auto actor = stage.get_character(e.actor_id)) actor->set_item_effect(e.effect.item_effect.item_id);
            return true;
        default:
            return false;
        }
    }
}
