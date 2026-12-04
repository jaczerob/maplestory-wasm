#include "MapSummons.h"

#include "../../Data/SkillData.h"

#include <cmath>

namespace jrc
{
    void MapSummons::change(const State& state, Action action, bool removed, bool animated)
    {
        auto found = summons.find(state.oid);
        if (found == summons.end())
        {
            if (removed) return;
            found = summons.emplace(state.oid, Summon{state, SkillData::source(state.skill)["summon"]}).first;
            if (!(animated && action == SPAWN && play(found->second, "summoned", true))) idle(found->second);
        }
        auto& summon = found->second;
        if (summon.dying) return;
        if (state.ball && !summon.state.ball) summon.ball = Animation(summon.art["attack1"]["info"]["ball"]);
        summon.state = state;
        if (removed || action == REMOVE)
        {
            summon.dying = play(summon, "die", true);
            if (!summon.dying) summons.erase(found);
            return;
        }
        if (action == ATTACK && play(summon, "attack1", true)) return;
        if (action == HIT && play(summon, "hit", true)) return;
        if (!summon.once) idle(summon);
    }

    bool MapSummons::play(Summon& summon, const std::string& pose, bool once)
    {
        const auto node = summon.art[pose];
        if (!node) return false;
        if (summon.pose != pose || once) summon.animation = Animation(node);
        summon.pose = pose;
        summon.once = once;
        return true;
    }

    // Moving summons use `move`, flying ones `fly`; others stand, falling back to whichever loop exists.
    void MapSummons::idle(Summon& summon)
    {
        const auto& state = summon.state;
        if (state.moving && play(summon, "move", false)) return;
        if (state.flying && play(summon, "fly", false)) return;
        if (play(summon, "stand", false) || play(summon, "fly", false) || play(summon, "move", false)) return;
        summon.pose.clear();
        summon.animation = Animation();
    }

    void MapSummons::update()
    {
        for (auto it = summons.begin(); it != summons.end();)
        {
            auto& summon = it->second;
            if (summon.state.ball) summon.ball.update();
            if (summon.animation.update() && summon.once)
            {
                if (summon.dying)
                {
                    it = summons.erase(it);
                    continue;
                }
                summon.once = false;
                idle(summon);
            }
            ++it;
        }
    }

    void MapSummons::draw(double viewx, double viewy, float alpha) const
    {
        for (const auto& [oid, summon] : summons)
        {
            const auto& at = summon.state.position;
            const Point<int16_t> position(static_cast<int16_t>(std::lround(at.x() + viewx)),
                static_cast<int16_t>(std::lround(at.y() + viewy)));
            // Summon art faces left.
            summon.animation.draw(DrawArgument(position, !summon.state.left), alpha);
            if (!summon.state.ball) continue;
            const auto& ball = summon.state.ball_position;
            summon.ball.draw(DrawArgument(Point<int16_t>(static_cast<int16_t>(std::lround(ball.x() + viewx)),
                static_cast<int16_t>(std::lround(ball.y() + viewy))), !summon.state.left), alpha);
        }
    }

    bool MapSummons::has_ball(int32_t oid) const
    {
        const auto found = summons.find(oid);
        return found != summons.end() && found->second.state.ball;
    }

    std::string MapSummons::pose(int32_t oid) const
    {
        const auto found = summons.find(oid);
        return found == summons.end() ? "" : found->second.pose;
    }
}
