#include "Navigation.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace jrc
{
    void Navigation::reset(const Physics& current, const MapInfo& info, float walk, float jump)
    {
        physics = &current;
        map = &info;
        walkforce = walk;
        jumpforce = jump;
        graph.clear();
    }

    bool Navigation::matches(float walk, float jump) const
    {
        return physics && walkforce == walk && jumpforce == jump;
    }

    double Navigation::travel_cost(const std::vector<Step>& path, Point<int16_t> origin) const
    {
        const double speed = std::max(0.1, static_cast<double>(walkforce) * 8);
        double cost = 0;
        for (const Step& step : path)
        {
            cost += std::abs(origin.x() - step.start.x()) / speed;
            if (step.action == WALK)
                cost += std::abs(step.end.x() - step.start.x()) / speed;
            cost += step.ticks + 1;
            if (step.action == CLIMB)
                cost += std::abs(step.exit_y - step.start.y()) / std::max(0.1f, walkforce * 6.25f);
            origin = step.end;
        }
        return cost;
    }

    std::optional<Navigation::Step> Navigation::simulate(Step step) const
    {
        PhysicsObject object;
        object.fhid = step.from;
        object.set_x(step.start.x());
        object.set_y(step.start.y());
        const auto& tree = physics->get_fht();
        object.fhslope = tree.get_fh(step.from).slope();
        bool airborne = false;
        if (step.action == CLIMB)
        {
            object.set_y(step.exit_y);
            object.hspeed = step.direction * walkforce * 8.0;
            object.vspeed = -jumpforce / 1.5;
            object.onground = false;
            airborne = true;
        }
        for (int tick = 0; tick < 250; ++tick)
        {
            if (object.onground)
            {
                object.hforce = step.direction * walkforce;
                object.set_flag(PhysicsObject::CHECKBELOW);
            }
            if (tick == step.runup && step.action == JUMP)
                object.vforce = -jumpforce;
            if (tick == 1 && step.action == DROP && step.direction == 0)
            {
                if (!object.enablejd)
                    return std::nullopt;
                object.set_y(object.groundbelow);
            }
            physics->move_object(object);
            airborne = airborne || !object.onground;
            if (airborne && object.onground)
            {
                if (object.fhid == step.from || object.fhid == 0 || tree.get_fh(object.fhid).is_wall())
                    return std::nullopt;
                step.to = object.fhid;
                step.end = object.get_position();
                step.ticks = tick + 1;
                return step;
            }
            // Do not invent jumps after a run-up has already carried us off the platform.
            if (step.action == JUMP && tick < step.runup && (airborne || object.fhid != step.from))
                return std::nullopt;
            if (object.get_y() >= tree.get_borders().second() - 1)
                return std::nullopt;
        }
        return std::nullopt;
    }

    const std::vector<Navigation::Step>& Navigation::edges(uint16_t from)
    {
        auto cached = graph.find(from);
        if (cached != graph.end())
            return cached->second;
        std::vector<Step> result;
        const auto& tree = physics->get_fht();
        const auto& floor = tree.get_fh(from);
        if (!from || floor.is_wall())
            return graph.emplace(from, std::move(result)).first->second;

        for (const auto neighbour : {floor.prev(), floor.next()})
        {
            const auto& next = tree.get_fh(neighbour);
            if (!neighbour || next.is_wall())
                continue;
            const int16_t x = neighbour == floor.prev() ? floor.l() : floor.r();
            const int16_t nx = neighbour == floor.prev() ? next.r() : next.l();
            if (std::abs(x - nx) <= 1 && std::abs(floor.ground_below(x) - next.ground_below(nx)) <= 1)
            {
                Step step;
                step.from = from;
                step.to = neighbour;
                step.start = {x, static_cast<int16_t>(floor.ground_below(x))};
                step.direction = neighbour == floor.prev() ? -1 : 1;
                const int16_t endx = static_cast<int16_t>(std::clamp<int>(nx + step.direction * 4, next.l(), next.r()));
                step.end = {endx, static_cast<int16_t>(next.ground_below(endx))};
                result.push_back(step);
            }
        }

        const auto add = [&](Step step)
        {
            if (auto landed = simulate(step))
            {
                auto found = std::find_if(result.begin(), result.end(), [&](const Step& existing)
                {
                    return existing.to == landed->to && existing.action == landed->action && existing.ladder == landed->ladder;
                });
                if (found == result.end())
                    result.push_back(*landed);
                else
                {
                    const auto& launch = tree.get_fh(from);
                    const auto clearance = [&](const Step& edge)
                    {
                        return std::min(edge.start.x() - launch.l(), launch.r() - edge.start.x());
                    };
                    // Keep launch points far enough from an edge for the approach to stop.
                    const int braking_clearance = static_cast<int>(std::ceil(walkforce * 8 * 4));
                    if (clearance(*found) < braking_clearance && clearance(*landed) > clearance(*found))
                        *found = *landed;
                }
            }
        };
        // shortcut: sample takeoffs every 24px; use adaptive sampling if narrow launch windows need support.
        const int left = std::max<int>(floor.l() + 2, tree.get_walls().first() + 2);
        const int right = std::min<int>(floor.r() - 2, tree.get_walls().second() - 2);
        for (int x = left; x <= right; x += 24)
        {
            for (int direction : {-1, 0, 1})
            {
                Step step;
                step.from = from;
                step.start = {static_cast<int16_t>(x), static_cast<int16_t>(floor.ground_below(x))};
                step.direction = direction;
                step.action = JUMP;
                step.runup = direction ? 20 : 0;
                add(step);
                step.action = DROP;
                step.runup = 0;
                add(step);
            }
        }

        for (size_t index = 0; index < map->get_ladders().size(); ++index)
        {
            const auto& ladder = map->get_ladders()[index];
            const int16_t x = ladder.get_x();
            if (!floor.hcontains(x))
                continue;
            const double y = floor.ground_below(x);
            if (y < ladder.top() - 6)
                continue;
            if (y > ladder.bottom() - 5)
            {
                PhysicsObject probe;
                probe.fhid = from;
                probe.set_x(x);
                probe.set_y(y);
                probe.vforce = -jumpforce;
                bool reachable = false;
                for (int tick = 0; tick < 150; ++tick)
                {
                    physics->move_object(probe);
                    if (ladder.inrange(probe.get_position(), true))
                    {
                        reachable = true;
                        break;
                    }
                    if (tick > 1 && probe.onground)
                        break;
                }
                if (!reachable)
                    continue;
            }
            Step step;
            step.action = CLIMB;
            step.from = from;
            step.ladder = static_cast<int>(index);
            step.start = {x, static_cast<int16_t>(y)};
            for (int exit : {ladder.top() - 6, ladder.bottom() + 6})
            {
                const uint16_t to = tree.get_fhid_below(x, exit);
                const auto& destination = tree.get_fh(to);
                if (to && to != from && !destination.is_wall())
                {
                    Step end = step;
                    end.to = to;
                    end.exit_y = static_cast<int16_t>(exit);
                    end.end = {x, static_cast<int16_t>(destination.ground_below(x))};
                    // Leaving above the rope must actually lead onto a nearby platform.
                    if (exit > ladder.bottom() || std::abs(end.end.y() - ladder.top()) <= 12)
                        result.push_back(end);
                }
            }
            for (int exit = ladder.top() + 4; exit <= ladder.bottom() - 4; exit += 24)
            {
                step.exit_y = static_cast<int16_t>(exit);
                for (int direction : {-1, 1})
                {
                    step.direction = direction;
                    add(step);
                }
            }
        }
        return graph.emplace(from, std::move(result)).first->second;
    }

    std::optional<std::vector<Navigation::Step>> Navigation::route(uint16_t from, Point<int16_t> origin, Point<int16_t> target)
    {
        if (!physics || !from)
            return std::nullopt;
        const auto& tree = physics->get_fht();
        const uint16_t destination = tree.get_fhid_below(target.x(), target.y() - 4);
        if (!destination)
            return std::nullopt;
        std::priority_queue<std::pair<double, uint16_t>, std::vector<std::pair<double, uint16_t>>, std::greater<>> pending;
        std::unordered_map<uint16_t, double> costs{{from, 0}};
        std::unordered_map<uint16_t, Step> previous;
        std::unordered_map<uint16_t, Point<int16_t>> positions{{from, origin}};
        pending.emplace(0, from);
        while (!pending.empty())
        {
            const auto [cost, current] = pending.top();
            pending.pop();
            if (cost > costs.at(current))
                continue;
            if (current == destination)
            {
                std::vector<Step> path;
                for (uint16_t id = destination; id != from; id = previous.at(id).from)
                    path.push_back(previous.at(id));
                std::reverse(path.begin(), path.end());
                Step finish;
                finish.from = destination;
                finish.to = destination;
                finish.start = positions.at(destination);
                finish.end = {target.x(), static_cast<int16_t>(tree.get_fh(destination).ground_below(target.x()))};
                path.push_back(finish);
                return path;
            }
            for (const Step& edge : edges(current))
            {
                const double speed = std::max(0.1, static_cast<double>(walkforce) * 8);
                const double distance = std::abs(positions.at(current).x() - edge.start.x()) / speed;
                const double walk = edge.action == WALK ? std::abs(edge.end.x() - edge.start.x()) / speed : 0;
                const double climb = edge.action == CLIMB ? std::abs(edge.exit_y - edge.start.y()) / std::max(0.1f, walkforce * 6.25f) : 0;
                const double next = cost + distance + walk + edge.ticks + climb + 1;
                auto known = costs.find(edge.to);
                if (known == costs.end() || next < known->second)
                {
                    costs[edge.to] = next;
                    previous[edge.to] = edge;
                    positions[edge.to] = edge.end;
                    pending.emplace(next, edge.to);
                }
            }
        }
        return std::nullopt;
    }
}
