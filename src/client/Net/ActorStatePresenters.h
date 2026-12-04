#pragma once
#include "../Character/ActorAuras.h"
#include "../Gameplay/MapleMap/MapSkillObjects.h"

#include "combat_attack.pb.h"
#include "field_state.pb.h"
#include "skills.pb.h"

#include <string>

// Presents other actors' typed status and the field's skill objects (F05/F06 presenter gaps, D10).
namespace jrc::actor_state
{
    // A full energy charge draws its aura; partial charges show nothing, as in v83.
    inline constexpr int32_t FULL_ENERGY = 10000;

    // Replaces the ailment auras with the mob skills' `affected` art; unknown or expired ailments show nothing.
    void show_ailments(ActorAuras& auras, const kitty_game_v1_PlayerAilment* ailments, pb_size_t count);
    // Combo orbs from the skill's `state` art; null or no orbs clears them.
    void show_combo(ActorAuras& auras, const kitty_game_v1_ComboSkillState* state);
    // The skill's `affected` aura while fully charged; null clears it.
    void show_energy(ActorAuras& auras, const kitty_game_v1_EnergyChargeState* state);
    // A spawned or snapshot actor's status; the owner's ailments belong to OwnerSkills.
    void show_actor(ActorAuras& auras, const kitty_game_v1_FieldActor& actor, bool with_ailments);
    // A held charge loops the skill's `keydown` art and answers its `prepare` action to pose; release or
    // cancellation clears it and answers empty.
    std::string show_charge(ActorAuras& auras, const kitty_game_v1_ChargedSkill& charged);

    void change_summon(MapSummons& summons, const kitty_game_v1_SummonState& state, kitty_game_v1_SummonAction action,
        bool removed, bool animated);
    void add_area(MapAreas& areas, const kitty_game_v1_PlayerArea& area);
    void change_area(MapAreas& areas, const kitty_game_v1_PlayerAreaChanged& change);
    void change_grenade(MapGrenades& grenades, const kitty_game_v1_ProjectileChanged& change);
}
