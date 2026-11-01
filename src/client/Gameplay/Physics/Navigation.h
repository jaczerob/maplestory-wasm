#pragma once

#include "Physics.h"
#include "../MapleMap/MapInfo.h"

#include <optional>
#include <vector>

namespace jrc
{
    class Navigation
    {
    public:
        enum Action { WALK, JUMP, DROP, CLIMB };
        struct Step
        {
            Action action = WALK;
            uint16_t from = 0;
            uint16_t to = 0;
            Point<int16_t> start;
            Point<int16_t> end;
            int direction = 0;
            int runup = 0;
            int ladder = -1;
            int16_t exit_y = 0;
            int ticks = 0;
        };

        void reset(const Physics& physics, const MapInfo& map, float walkforce, float jumpforce);
        std::optional<std::vector<Step>> route(uint16_t from, Point<int16_t> origin, Point<int16_t> target);
        double travel_cost(const std::vector<Step>& path, Point<int16_t> origin) const;
        bool matches(float walkforce, float jumpforce) const;

    private:
        const std::vector<Step>& edges(uint16_t from);
        std::optional<Step> simulate(Step step) const;

        const Physics* physics = nullptr;
        const MapInfo* map = nullptr;
        float walkforce = 0;
        float jumpforce = 0;
        std::unordered_map<uint16_t, std::vector<Step>> graph;
    };
}
