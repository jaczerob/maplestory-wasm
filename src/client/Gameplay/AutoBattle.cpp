#include "AutoBattle.h"

#include "Combat/Combat.h"
#include "../Character/Player.h"
#include "../Data/SkillData.h"
#include "../Data/ItemData.h"
#include "../Net/HeldSkills.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

namespace jrc
{
    namespace
    {
        bool healing_skill(int32_t skill)
        {
            // Summon HP is not player recovery.
            return skill == 2301002 || skill % 10000000 == 1001;
        }
    }
    bool AutoBattle::command(const std::string& text)
    {
        std::string lowered = text;
        std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](unsigned char c) { return std::tolower(c); });
        return lowered == "/autobattle" || lowered == "/ab";
    }

    bool AutoBattle::manual_control(KeyType::Id type, int32_t key)
    {
        if (type == KeyType::SKILL)
            return SkillData::get(key).is_attack() || Combat::is_movement_skill(key);
        return type == KeyType::ACTION && (key == KeyAction::LEFT || key == KeyAction::RIGHT ||
            key == KeyAction::UP || key == KeyAction::DOWN || key == KeyAction::JUMP || key == KeyAction::ATTACK);
    }

    std::vector<int32_t> AutoBattle::skills(const Keyboard& keyboard)
    {
        std::vector<int32_t> result;
        for (const uint8_t key : keyboard.get_quickslots())
        {
            const auto mapping = keyboard.get_maple_mapping(key);
            if (mapping.type == KeyType::SKILL && mapping.action > 0 &&
                std::find(result.begin(), result.end(), mapping.action) == result.end())
                result.push_back(mapping.action);
        }
        return result;
    }

    bool AutoBattle::needs_recovery(int value, int maximum, int threshold)
    {
        return value >= 0 && maximum > value && threshold > 0 &&
            static_cast<int64_t>(value) * 100 <= static_cast<int64_t>(maximum) * std::min(100, threshold);
    }

    bool AutoBattle::toggle(Player& player)
    {
        if (enabled)
            stop(player);
        else if (!player.is_dead() && player.get_stats().get_stat(Maplestat::HP) > 0 && !player.is_underwater())
        {
            suspend(player);
            enabled = true;
            next_skill = 0;
            retry_at.clear();
            skipped_until.clear();
            awaiting_recovery = false;
            recover_at = {};
        }
        return enabled;
    }

    void AutoBattle::action(Player& player, KeyAction::Id key, bool down)
    {
        if (player.is_key_down(key) != down)
            player.send_action(key, down);
        held[key] = down;
    }

    void AutoBattle::direction(Player& player, int horizontal, int vertical)
    {
        action(player, KeyAction::LEFT, horizontal < 0);
        action(player, KeyAction::RIGHT, horizontal > 0);
        action(player, KeyAction::UP, vertical < 0);
        action(player, KeyAction::DOWN, vertical > 0);
        if (horizontal)
            player.set_direction(horizontal > 0);
    }

    void AutoBattle::jump(Player& player)
    {
        action(player, KeyAction::JUMP, true);
        action(player, KeyAction::JUMP, false);
    }

    void AutoBattle::suspend(Player& player)
    {
        for (const auto& key : held)
            if (key.second)
                player.send_action(key.first, false);
        held.clear();
        path.clear();
        target = 0;
        climb_exit_direction = 0;
        reset_step();
        search_at = {};
    }

    void AutoBattle::stop(Player& player)
    {
        suspend(player);
        enabled = false;
        navigation = Navigation();
    }

    bool AutoBattle::recover(Player& player, Combat& combat, const Keyboard& keyboard,
        int hp_threshold, int mp_threshold, Clock::time_point now)
    {
        const auto& stats = player.get_stats();
        const auto& inventory = player.get_inventory();
        const int hp = stats.get_stat(Maplestat::HP);
        const int mp = stats.get_stat(Maplestat::MP);
        if (awaiting_recovery && now < recover_deadline &&
            ((hp == pending_hp && mp == pending_mp) ||
                (pending_item && inventory.count_items(pending_item) >= pending_count)))
            return false;
        if (now < recover_at)
            return false;
        awaiting_recovery = false;
        const bool health = needs_recovery(hp, stats.get_total(Equipstat::HP), hp_threshold);
        const bool mana = needs_recovery(mp, stats.get_total(Equipstat::MP), mp_threshold);
        const auto wait_for_result = [&](int32_t item)
        {
            pending_item = item;
            pending_count = inventory.count_items(item);
            pending_hp = stats.get_stat(Maplestat::HP);
            pending_mp = stats.get_stat(Maplestat::MP);
            awaiting_recovery = true;
            recover_at = now + std::chrono::milliseconds(500);
            // shortcut: item use has no request IDs; retry after 3s, use explicit acknowledgments if the protocol gains them.
            recover_deadline = now + std::chrono::seconds(3);
        };
        if (health)
            for (const int32_t skill : skills(keyboard))
                if (healing_skill(skill) && now >= cast_at && now >= retry_at[skill] &&
                    !player.has_active_skill(skill) && combat.can_use_move(skill))
                {
                    direction(player, 0);
                    if (combat.use_move(skill))
                    {
                        cast_at = now + std::chrono::milliseconds(120);
                        retry_at[skill] = now + std::chrono::seconds(1);
                        wait_for_result(0);
                        return true;
                    }
                }
        for (const bool for_hp : {true, false})
        {
            if (!(for_hp ? health : mana))
                continue;
            for (const uint8_t key : keyboard.get_quickslots())
            {
                const auto mapping = keyboard.get_maple_mapping(key);
                if (mapping.type != KeyType::ITEM || inventory.count_items(mapping.action) <= 0)
                    continue;
                const auto& item = ItemData::get(mapping.action);
                if (for_hp ? item.restores_hp() : item.restores_mp())
                {
                    wait_for_result(mapping.action);
                    player.use_item(mapping.action);
                    return true;
                }
            }
        }
        return false;
    }

    bool AutoBattle::use_skill(Player& player, Combat& combat, const std::vector<int32_t>& selected, Clock::time_point now)
    {
        if (now < cast_at || !player.can_attack())
            return false;
        for (size_t i = 0; i < selected.size(); ++i)
        {
            const size_t index = (next_skill + i) % selected.size();
            const int32_t skill = selected[index];
            const auto& data = SkillData::get(skill);
            if (data.is_passive() || healing_skill(skill) || held_skills::held(skill) || now < retry_at[skill] ||
                (!data.is_attack() && player.has_active_skill(skill)) || !combat.can_use_move(skill))
                continue;
            if (data.is_attack() && (!target || !combat.can_hit(skill, target)))
                continue;
            direction(player, 0);
            if (combat.use_move(skill))
            {
                next_skill = (index + 1) % selected.size();
                cast_at = now + std::chrono::milliseconds(120);
                if (!data.is_attack())
                    retry_at[skill] = now + std::chrono::seconds(1);
                else
                {
                    path.clear();
                    reset_step();
                }
                return true;
            }
        }
        return false;
    }

    void AutoBattle::update(Player& player, Combat& combat, MapMobs& mobs, const Physics& physics,
        const MapInfo& map, const Keyboard& keyboard, int hp_threshold, int mp_threshold, Clock::time_point now)
    {
        if (!enabled)
            return;
        if (player.is_dead() || player.get_stats().get_stat(Maplestat::HP) <= 0 || player.is_underwater())
        {
            stop(player);
            return;
        }
        if (recover(player, combat, keyboard, hp_threshold, mp_threshold, now))
            return;
        const auto position = player.get_position();
        const auto selected = skills(keyboard);
        std::vector<int32_t> available_moves;
        if (combat.can_use_move(0))
            available_moves.push_back(0);
        for (const int32_t skill : selected)
            if (!held_skills::held(skill) && combat.can_use_move(skill))
                available_moves.push_back(skill);
        if (!navigation.matches(player.get_walkforce(), player.get_jumpforce()))
        {
            navigation.reset(physics, map, player.get_walkforce(), player.get_jumpforce());
            path.clear();
            reset_step();
        }
        const auto attack_route = [&](int32_t oid, Point<int16_t> target_position, uint16_t from,
            Point<int16_t> origin)
            -> std::optional<std::vector<Navigation::Step>>
        {
            auto route = navigation.route(from, origin, target_position);
            if (!route)
                return std::nullopt;
            const uint16_t destination = physics.get_fht().get_fhid_below(target_position.x(), target_position.y() - 4);
            if (!destination)
                return std::nullopt;
            const auto& floor = physics.get_fht().get_fh(destination);
            int best_x = 0;
            int best_distance = std::numeric_limits<int>::max();
            if (floor.r() - floor.l() <= 2)
                return std::nullopt;
            const int start_x = std::clamp<int>(target_position.x(), floor.l() + 1, floor.r() - 1);
            // shortcut: sample every 8px within 1024px of the target; refine if narrow attack windows are missed.
            for (int offset = 0; offset <= std::min(1024, static_cast<int>(floor.r() - floor.l())); offset += 8)
            {
                const int directions[] = {-1, 1};
                for (int index = 0; index < (offset == 0 ? 1 : 2); ++index)
                {
                    const int x = std::clamp(start_x + directions[index] * offset, static_cast<int>(floor.l()) + 1,
                        static_cast<int>(floor.r()) - 1);
                    const Point<int16_t> candidate{static_cast<int16_t>(x), static_cast<int16_t>(floor.ground_below(x))};
                    const bool can_attack = std::any_of(available_moves.begin(), available_moves.end(), [&](int32_t move)
                    {
                        return combat.can_hit_at(move, oid, candidate);
                    });
                    const int distance = std::abs(x - route->back().start.x());
                    if (can_attack && distance < best_distance)
                    {
                        best_x = x;
                        best_distance = distance;
                    }
                }
            }
            if (best_distance == std::numeric_limits<int>::max())
                return std::nullopt;
            route->back().end = {static_cast<int16_t>(best_x), static_cast<int16_t>(floor.ground_below(best_x))};
            return route;
        };
        if (target && !mobs.is_alive(target))
        {
            suspend(player);
        }
        if (!target && now >= search_at)
        {
            search_at = now + std::chrono::milliseconds(500);
            for (auto iter = skipped_until.begin(); iter != skipped_until.end();)
                iter = iter->second <= now ? skipped_until.erase(iter) : std::next(iter);
            double best_cost = std::numeric_limits<double>::infinity();
            int selected_climb_exit = 0;
            for (const int32_t oid : mobs.alive_by_distance(position))
            {
                if (skipped_until.count(oid))
                    continue;
                const auto mob_position = mobs.get_mob_position(oid);
                const bool hittable = std::any_of(available_moves.begin(), available_moves.end(), [&](int32_t move)
                {
                    return combat.can_hit(move, oid);
                });
                auto route = std::optional<std::vector<Navigation::Step>>{};
                int candidate_climb_exit = 0;
                double route_cost = std::numeric_limits<double>::infinity();
                if (player.is_climbing())
                {
                    const auto ladder = player.get_ladder();
                    if (!ladder)
                        continue;
                    for (const int exit_direction : {-1, 1})
                    {
                        const int16_t exit_y = exit_direction < 0 ? ladder->top() - 6 : ladder->bottom() + 6;
                        const uint16_t from = physics.get_fht().get_fhid_below(ladder->get_x(), exit_y);
                        if (!from)
                            continue;
                        const auto& floor = physics.get_fht().get_fh(from);
                        const Point<int16_t> exit_position{ladder->get_x(), static_cast<int16_t>(floor.ground_below(ladder->get_x()))};
                        auto candidate = navigation.route(from, exit_position, mob_position);
                        if (!candidate)
                            continue;
                        const double cost = std::abs(exit_y - position.y()) / std::max(0.1f, player.get_climbforce()) +
                            navigation.travel_cost(*candidate, exit_position);
                        if (cost < route_cost)
                        {
                            route = std::move(candidate);
                            route_cost = cost;
                            candidate_climb_exit = exit_direction;
                        }
                    }
                }
                else if (!hittable)
                {
                    route = attack_route(oid, mob_position, player.get_phobj().fhid, position);
                    if (route)
                        route_cost = navigation.travel_cost(*route, position);
                }
                if (!route && !hittable)
                    continue;
                const double cost = hittable ? 0 : route_cost;
                if (cost >= best_cost)
                    continue;
                best_cost = cost;
                target = oid;
                planned_target = mob_position;
                path = route ? std::move(*route) : std::vector<Navigation::Step>{};
                selected_climb_exit = candidate_climb_exit;
                reset_step();
            }
            climb_exit_direction = selected_climb_exit;
        }
        const bool between_steps = step_deadline == Clock::time_point{};
        if (target && !climb_exit_direction && !track_step(player, now))
        {
            skipped_until[target] = now + std::chrono::seconds(10);
            suspend(player);
            return;
        }
        if (target && !player.is_attacking())
            player.set_direction(mobs.get_mob_body_position(target).x() > position.x());
        if (use_skill(player, combat, selected, now) || player.is_attacking())
            return;
        if (!target)
        {
            direction(player, 0);
            return;
        }
        if (player.is_climbing() && climb_exit_direction)
        {
            const auto ladder = player.get_ladder();
            if (ladder)
                direction(player, 0, climb_exit_direction);
            return;
        }
        if (!player.is_climbing() && climb_exit_direction)
        {
            climb_exit_direction = 0;
            path.clear();
            reset_step();
        }
        if (std::find(available_moves.begin(), available_moves.end(), 0) != available_moves.end() && combat.can_hit(0, target))
        {
            direction(player, 0);
            if (combat.use_move(0))
            {
                path.clear();
                reset_step();
            }
            return;
        }
        const auto targetpos = mobs.get_mob_position(target);
        if (player.get_phobj().onground && (path.empty() || (between_steps &&
            (std::abs(targetpos.x() - planned_target.x()) > 32 || std::abs(targetpos.y() - planned_target.y()) > 24))))
        {
            auto route = attack_route(target, targetpos, player.get_phobj().fhid, position);
            if (!route)
            {
                skipped_until[target] = now + std::chrono::seconds(10);
                suspend(player);
                return;
            }
            path = std::move(*route);
            planned_target = targetpos;
            reset_step();
        }
        follow(player, map, now);
    }

    void AutoBattle::reset_step()
    {
        step_tick = -1;
        step_deadline = {};
    }

    bool AutoBattle::track_step(const Player& player, Clock::time_point now)
    {
        if (path.empty())
            return true;
        const auto& step = path.front();
        const auto position = player.get_position();
        auto waypoint = step.action == Navigation::WALK || step_tick >= 0 ? step.end : step.start;
        if (step.action == Navigation::CLIMB && step_tick >= 0 && !departed)
            waypoint = {step.start.x(), step.exit_y};
        const double distance = std::hypot(waypoint.x() - position.x(), waypoint.y() - position.y());
        if (step_deadline == Clock::time_point{})
        {
            const auto approach = step.action == Navigation::WALK ? step.end : step.start;
            const double walk_ticks = std::abs(approach.x() - position.x()) / std::max(0.1f, player.get_walkforce() * 8);
            const double climb_ticks = step.action == Navigation::CLIMB ?
                std::abs(step.exit_y - step.start.y()) / std::max(0.1f, player.get_climbforce()) : 0;
            step_deadline = now + std::chrono::milliseconds(
                static_cast<int64_t>((walk_ticks + climb_ticks + step.ticks) * Constants::TIMESTEP) + 6000);
            progress_at = now;
            progress_distance = distance;
        }
        else if (distance + 2 < progress_distance)
        {
            progress_distance = distance;
            progress_at = now;
        }
        return now < step_deadline && now - progress_at < std::chrono::seconds(6);
    }

    void AutoBattle::follow(Player& player, const MapInfo& map, Clock::time_point now)
    {
        if (path.empty())
            return;
        if (step_deadline == Clock::time_point{})
            track_step(player, now);
        const auto& step = path.front();
        auto& object = player.get_phobj();
        const auto position = player.get_position();
        const auto finish = [&]()
        {
            direction(player, 0);
            path.erase(path.begin());
            reset_step();
        };
        if (step.action == Navigation::WALK)
        {
            const int dx = step.end.x() - position.x();
            if (object.onground && object.fhid == step.to && std::abs(dx) <= 5)
                finish();
            else
                direction(player, dx < -3 ? -1 : dx > 3 ? 1 : 0);
            return;
        }
        if (step_tick < 0)
        {
            const int dx = step.start.x() - position.x();
            direction(player, dx < -3 ? -1 : dx > 3 ? 1 : 0);
            if (std::abs(dx) > 4 || !object.onground || std::abs(object.hspeed) > 0.08)
                return;
            step_tick = 0;
            progress_at = now;
            progress_distance = std::numeric_limits<double>::infinity();
            airborne = false;
            departed = false;
        }
        if (object.onground && object.fhid == step.to)
        {
            finish();
            return;
        }
        if (step.action == Navigation::CLIMB)
        {
            const auto& ladder = map.get_ladders().at(step.ladder);
            const bool up = step.exit_y < step.start.y();
            if (!departed)
            {
                direction(player, 0, up ? -1 : 1);
                if (!player.is_climbing())
                {
                    player.set_ladder(map.findladder(position, up));
                    if (!player.is_climbing() && object.onground && now >= jump_at)
                    {
                        jump(player);
                        jump_at = now + std::chrono::milliseconds(500);
                    }
                }
                if (player.is_climbing() && step.direction &&
                    (up ? position.y() <= step.exit_y : position.y() >= step.exit_y))
                {
                    direction(player, step.direction);
                    jump(player);
                    departed = true;
                    progress_at = now;
                    progress_distance = std::numeric_limits<double>::infinity();
                }
                if (!step.direction && (up ? position.y() < ladder.top() - 5 : position.y() > ladder.bottom() + 5))
                {
                    direction(player, 0);
                    departed = true;
                    progress_at = now;
                    progress_distance = std::numeric_limits<double>::infinity();
                }
            }
        }
        else
        {
            direction(player, step.direction);
            if (step.action == Navigation::JUMP && step_tick == step.runup)
                jump(player);
            if (step.action == Navigation::DROP && step.direction == 0 && step_tick == 1)
            {
                action(player, KeyAction::DOWN, true);
                jump(player);
                action(player, KeyAction::DOWN, false);
            }
            if (!object.onground)
                airborne = true;
            if (airborne && object.onground)
            {
                path.clear();
                reset_step();
                direction(player, 0);
                return;
            }
        }
        ++step_tick;
    }
}
