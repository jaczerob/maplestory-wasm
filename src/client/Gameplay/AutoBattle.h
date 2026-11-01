#pragma once

#include "Physics/Navigation.h"
#include "../IO/Keyboard.h"

#include <chrono>
#include <unordered_map>

namespace jrc
{
    class Player;
    class Combat;
    class MapMobs;

    class AutoBattle
    {
    public:
        using Clock = std::chrono::steady_clock;
        bool toggle(Player& player);
        void stop(Player& player);
        void suspend(Player& player);
        bool active() const { return enabled; }
        void update(Player& player, Combat& combat, MapMobs& mobs, const Physics& physics,
            const MapInfo& map, const Keyboard& keyboard, int hp_threshold, int mp_threshold = 50,
            Clock::time_point now = Clock::now());
        static bool manual_control(KeyType::Id type, int32_t action);
        static std::vector<int32_t> skills(const Keyboard& keyboard);
        static bool needs_recovery(int value, int maximum, int threshold);
        static bool command(const std::string& text);

    private:
        void action(Player& player, KeyAction::Id key, bool down);
        void direction(Player& player, int horizontal, int vertical = 0);
        void jump(Player& player);
        void follow(Player& player, const MapInfo& map, Clock::time_point now);
        void reset_step();
        bool track_step(const Player& player, Clock::time_point now);
        bool recover(Player& player, Combat& combat, const Keyboard& keyboard, int hp_threshold, int mp_threshold, Clock::time_point now);
        bool use_skill(Player& player, Combat& combat, const std::vector<int32_t>& skills, Clock::time_point now);

        bool enabled = false;
        std::map<KeyAction::Id, bool> held;
        Navigation navigation;
        int32_t target = 0;
        size_t next_skill = 0;
        std::vector<Navigation::Step> path;
        Point<int16_t> planned_target;
        Clock::time_point progress_at{};
        Clock::time_point step_deadline{};
        double progress_distance = 0;
        Clock::time_point search_at{};
        Clock::time_point jump_at{};
        Clock::time_point cast_at{};
        Clock::time_point recover_at{};
        Clock::time_point recover_deadline{};
        int32_t pending_item = 0;
        int32_t pending_count = 0;
        int pending_hp = 0;
        int pending_mp = 0;
        bool awaiting_recovery = false;
        std::unordered_map<int32_t, Clock::time_point> retry_at;
        std::unordered_map<int32_t, Clock::time_point> skipped_until;
        int step_tick = -1;
        bool airborne = false;
        bool departed = false;
        int climb_exit_direction = 0;
    };
}
