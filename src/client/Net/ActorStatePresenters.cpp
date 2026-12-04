#include "ActorStatePresenters.h"

#include "../Data/SkillData.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <cstdint>

namespace jrc::actor_state
{
    namespace
    {
        // Mob skill art with `pos` 1 is anchored above the head; the rest stands on the feet.
        constexpr Point<int16_t> HEAD{0, -65};
        // Combo Attack art has five orb frames.
        constexpr int32_t MAX_ORBS = 5;

        Point<int16_t> point(const kitty_game_v1_MotionPosition& position)
        {
            return {static_cast<int16_t>(position.x), static_cast<int16_t>(position.y)};
        }

        int32_t remaining(uint32_t ms)
        {
            return static_cast<int32_t>(std::min<uint32_t>(ms, INT32_MAX));
        }
    }

    void show_ailments(ActorAuras& auras, const kitty_game_v1_PlayerAilment* ailments, pb_size_t count)
    {
        auras.clear_ailments();
        for (pb_size_t i = 0; i < count; ++i)
        {
            const auto& ailment = ailments[i];
            const auto art = nl::nx::skill["MobSkill.img"][std::to_string(ailment.mob_skill_id)]["level"]
                [std::to_string(ailment.mob_skill_level)]["affected"];
            if (ailment.kind <= kitty_game_v1_AilmentKind_AILMENT_KIND_UNSPECIFIED || !art) continue;
            const Point<int16_t> offset = art["pos"].get_integer() == 1 ? HEAD : Point<int16_t>{};
            auras.set(ailment.kind, Animation(art), offset, remaining(ailment.remaining_ms));
        }
    }

    void show_combo(ActorAuras& auras, const kitty_game_v1_ComboSkillState* state)
    {
        std::vector<Texture> orbs;
        const auto art = state ? SkillData::source(state->skill_id)["state"] : nl::node{};
        for (int32_t i = 1; art && i <= std::min(state->orbs, MAX_ORBS); ++i)
            if (const auto orb = art[std::to_string(i)]) orbs.emplace_back(orb);
        auras.set_orbs(std::move(orbs), state ? remaining(state->remaining_ms) : 0);
    }

    void show_energy(ActorAuras& auras, const kitty_game_v1_EnergyChargeState* state)
    {
        if (!state || state->value < FULL_ENERGY) return auras.clear(ActorAuras::ENERGY);
        const auto art = SkillData::source(state->skill_id)["affected"];
        if (!art) return auras.clear(ActorAuras::ENERGY);
        auras.set(ActorAuras::ENERGY, Animation(art), {}, remaining(state->remaining_ms));
    }

    void show_actor(ActorAuras& auras, const kitty_game_v1_FieldActor& actor, bool with_ailments)
    {
        if (with_ailments) show_ailments(auras, actor.ailments, actor.ailments_count);
        show_combo(auras, actor.has_combo ? &actor.combo : nullptr);
        show_energy(auras, actor.has_energy_charge ? &actor.energy_charge : nullptr);
    }

    std::string show_charge(ActorAuras& auras, const kitty_game_v1_ChargedSkill& charged)
    {
        if (charged.phase != kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_HELD)
        {
            if (charged.phase != kitty_game_v1_ChargedSkillPhase_CHARGED_SKILL_PHASE_UNSPECIFIED)
                auras.clear(ActorAuras::CHARGE);
            return {};
        }
        const auto skill = SkillData::source(charged.skill_id);
        if (const auto keydown = skill["keydown"])
            auras.set(ActorAuras::CHARGE, Animation(keydown), {}, ActorAuras::UNTIL_CLEARED);
        return skill["prepare"]["action"].get_string();
    }

    void change_summon(MapSummons& summons, const kitty_game_v1_SummonState& state, kitty_game_v1_SummonAction action,
        bool removed, bool animated)
    {
        // v83 stances: odd faces left. Movement 3 hovers above the owner.
        const MapSummons::State shown{state.object_id, state.owner_actor_id, state.skill_id, point(state.position),
            (state.stance & 1) != 0, state.moving, state.movement == 3, state.has_projectile, point(state.projectile.position)};
        const auto kind = action == kitty_game_v1_SummonAction_SUMMON_ACTION_SPAWN ? MapSummons::SPAWN
            : action == kitty_game_v1_SummonAction_SUMMON_ACTION_ATTACK ? MapSummons::ATTACK
            : action == kitty_game_v1_SummonAction_SUMMON_ACTION_HIT ? MapSummons::HIT
            : action == kitty_game_v1_SummonAction_SUMMON_ACTION_REMOVE ? MapSummons::REMOVE : MapSummons::NONE;
        summons.change(shown, kind, removed, animated);
    }

    void add_area(MapAreas& areas, const kitty_game_v1_PlayerArea& area)
    {
        const auto lt = point(area.left_top), rb = point(area.right_bottom);
        // A mob's area (D13 poison mist) draws its MobSkill.img level's tiles; a player's its skill's.
        const nl::node tile = area.owner_mob_object_id ? nl::nx::skill["MobSkill.img"][std::to_string(area.skill_id)]["level"]
            [std::to_string(area.level)]["tile"] : SkillData::source(area.skill_id)["tile"];
        areas.add(area.object_id, tile, {lt.x(), rb.x(), lt.y(), rb.y()}, remaining(area.remaining_ms));
    }

    void change_area(MapAreas& areas, const kitty_game_v1_PlayerAreaChanged& change)
    {
        if (change.which_change == kitty_game_v1_PlayerAreaChanged_spawned_tag) add_area(areas, change.change.spawned);
        else if (change.which_change == kitty_game_v1_PlayerAreaChanged_removed_object_id_tag)
            areas.remove(change.change.removed_object_id);
    }

    void change_grenade(MapGrenades& grenades, const kitty_game_v1_ProjectileChanged& change)
    {
        const auto state = [](const kitty_game_v1_FieldProjectile& p) {
            return MapGrenades::State{p.object_id, p.skill_id, point(p.position), !p.facing_right};
        };
        switch (change.which_change)
        {
        case kitty_game_v1_ProjectileChanged_checkpoint_tag: grenades.checkpoint(state(change.change.checkpoint)); break;
        case kitty_game_v1_ProjectileChanged_detonated_tag: grenades.detonate(state(change.change.detonated)); break;
        case kitty_game_v1_ProjectileChanged_removed_object_id_tag: grenades.remove(change.change.removed_object_id); break;
        default: break;
        }
    }
}
