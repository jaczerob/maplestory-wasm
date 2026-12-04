#include "TypedField.h"

#include "../Gameplay/Stage.h"

#include <algorithm>

namespace jrc::game
{
    namespace
    {
        constexpr int32_t BODY_PRESSURE = 21101003;
        // The server damages one mob at most once a second; pruning keeps the throttle small.
        constexpr int64_t BODY_PRESSURE_MS = 1000;
        constexpr size_t BODY_PRESSURE_PRUNE = 64;
        constexpr int32_t SEDUCE = 128;
    }

    // Only a report already queued this batch carries a skill; the AI casts again later otherwise.
    void TypedField::request_mob_skill(int32_t oid, int32_t skill_id, int32_t level)
    {
        auto pending = std::find_if(mob_reports_.begin(), mob_reports_.end(), [oid](const auto& r) { return r.object_id == oid; });
        if (pending == mob_reports_.end()) return;
        pending->has_skill = true;
        pending->skill = {skill_id, level};
    }

    void TypedField::body_pressure(int32_t oid, int64_t now_ms)
    {
        if (!active_ || portal_ || !buff_sources_.count(BODY_PRESSURE)) return;
        if (auto last = body_pressure_.find(oid); last != body_pressure_.end() && now_ms - last->second < BODY_PRESSURE_MS) return;
        if (!samples_.empty() && !flush()) return; // The server measures the touch from the reported position.
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_report_body_pressure_hit_tag;
        cmd.body.report_body_pressure_hit.mob_object_id = oid;
        if (!send(cmd)) return;
        if (body_pressure_.size() >= BODY_PRESSURE_PRUNE)
            for (auto it = body_pressure_.begin(); it != body_pressure_.end();)
                it = now_ms - it->second >= BODY_PRESSURE_MS ? body_pressure_.erase(it) : std::next(it);
        body_pressure_[oid] = now_ms;
    }

    void TypedField::mob_skill_cast(const kitty_game_v1_MobSkillCast& cast)
    {
        if (cast.skill_id == SEDUCE) seducer_ = cast.object_id;
        Stage::get().get_mobs().show_skill(cast.object_id, cast.skill_id, cast.level);
    }

    void TypedField::mob_healed(const kitty_game_v1_MobHealed& heal)
    {
        Stage::get().get_combat().show_mob_heal(heal.object_id, heal.amount);
    }

    // Each ailment the owner newly has plays its MobSkill.img `affected` animation; other actors are not shown here.
    void TypedField::ailments(int32_t actor_id, const kitty_game_v1_ActorAilments& list)
    {
        if (actor_id != owner_) return;
        std::unordered_set<int32_t> kinds;
        for (pb_size_t i = 0; i < list.ailments_count; ++i) {
            const auto& ailment = list.ailments[i];
            kinds.insert(ailment.kind);
            if (!ailments_.count(ailment.kind))
                Stage::get().get_combat().show_affected(ailment.mob_skill_id, ailment.mob_skill_level);
        }
        ailments_ = std::move(kinds);
    }
}
