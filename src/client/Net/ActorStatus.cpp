#include "TypedField.h"

#include "ActorStatePresenters.h"
#include "../Gameplay/Stage.h"

// TypedField glue for other actors' status and the field's skill objects; presentation is in ActorStatePresenters.
namespace jrc::game
{
    bool TypedField::actor_status_effect(const kitty_game_v1_ActorEffect& e)
    {
        const bool status = e.which_effect == kitty_game_v1_ActorEffect_ailments_tag ||
            e.which_effect == kitty_game_v1_ActorEffect_combo_skill_tag ||
            e.which_effect == kitty_game_v1_ActorEffect_energy_charge_tag;
        if (!status) return false;
        auto character = Stage::get().get_character(e.actor_id);
        if (!character) return true;
        auto& auras = character->get_auras();
        switch (e.which_effect)
        {
        case kitty_game_v1_ActorEffect_ailments_tag:
            // The owner's ailments are presented from OwnerSkills.
            if (e.actor_id != owner_) actor_state::show_ailments(auras, e.effect.ailments.ailments, e.effect.ailments.ailments_count);
            break;
        case kitty_game_v1_ActorEffect_combo_skill_tag:
            actor_state::show_combo(auras, e.effect.combo_skill.has_state ? &e.effect.combo_skill.state : nullptr);
            break;
        default:
            actor_state::show_energy(auras, e.effect.energy_charge.has_state ? &e.effect.energy_charge.state : nullptr);
            break;
        }
        return true;
    }

    void TypedField::show_actor_state(const kitty_game_v1_FieldActor& actor)
    {
        const auto id = actor.character.character_id;
        if (auto character = Stage::get().get_character(id)) actor_state::show_actor(character->get_auras(), actor, id != owner_);
        show_actor_tags(actor); // Net/TypedPresentation.cpp
    }

    // Like SPAWN_SUMMON and the area and grenade spawns, a new field shows the ones already there.
    void TypedField::field_skill_objects(const kitty_game_v1_FieldSnapshot& field)
    {
        Stage::get().get_player().get_auras().clear(); // The owner's look persists across fields.
        auto& objects = Stage::get().get_skill_objects();
        for (pb_size_t i = 0; i < field.summons_count; ++i)
            actor_state::change_summon(objects.summons, field.summons[i], kitty_game_v1_SummonAction_SUMMON_ACTION_UNSPECIFIED,
                false, false);
        for (pb_size_t i = 0; i < field.player_areas_count; ++i) actor_state::add_area(objects.areas, field.player_areas[i]);
    }

    void TypedField::area_changed(const kitty_game_v1_PlayerAreaChanged& change)
    {
        actor_state::change_area(Stage::get().get_skill_objects().areas, change);
    }

    void TypedField::projectile_changed(const kitty_game_v1_ProjectileChanged& change)
    {
        actor_state::change_grenade(Stage::get().get_skill_objects().grenades, change);
    }

    // Another actor's held charge holds its prepare pose under the skill's keydown loop; the owner predicted its own.
    void TypedField::charged(int32_t actor_id, const kitty_game_v1_ChargedSkill& charge)
    {
        if (actor_id == owner_) return;
        auto character = Stage::get().get_character(actor_id);
        if (!character) return;
        if (const auto action = actor_state::show_charge(character->get_auras(), charge); !action.empty())
            character->attack(action);
    }
}
