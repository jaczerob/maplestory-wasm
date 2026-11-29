//////////////////////////////////////////////////////////////////////////////
// This file is part of the Journey MMORPG client                           //
// Copyright © 2015-2016 Daniel Allendorf                                   //
//                                                                          //
// This program is free software: you can redistribute it and/or modify     //
// it under the terms of the GNU Affero General Public License as           //
// published by the Free Software Foundation, either version 3 of the       //
// License, or (at your option) any later version.                          //
//                                                                          //
// This program is distributed in the hope that it will be useful,          //
// but WITHOUT ANY WARRANTY; without even the implied warranty of           //
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the            //
// GNU Affero General Public License for more details.                      //
//                                                                          //
// You should have received a copy of the GNU Affero General Public License //
// along with this program.  If not, see <http://www.gnu.org/licenses/>.    //
//////////////////////////////////////////////////////////////////////////////
#pragma once
#include "Attack.h"
#include "RegularAttack.h"
#include "Skill.h"

#include "../MapleMap/MapChars.h"
#include "../MapleMap/MapMobs.h"
#include "../MapleMap/MapReactors.h"
#include "../Physics/Physics.h"

#include "../../Character/Player.h"
#include "../../Template/TimedQueue.h"

#include <utility>

namespace jrc
{
    class Combat
    {
    public:
        Combat(Player& player, MapChars& chars, MapMobs& mobs, MapReactors& reactors,
            Physics& physics);

        // Draw bullets, damage numbers etc.
        void draw(double viewx, double viewy, float alpha) const;
        // Poll attacks, damage effects, etc.
        void update();

        // Make the player use a special move. Returns true if the move was used.
        bool use_move(int32_t move_id);
        // A skill key release ends its typed hold.
        void release_move(int32_t move_id);
        // Fires the due pulse of an open typed continuous hold; a pulse the player cannot use ends the hold.
        void pulse_held();
        // Plays the owner's pose for a typed charge the server released.
        void show_release(int32_t skill_id);
        // Moves the owner to a typed teleport's destination with the v83 teleport presentation.
        void teleported(int32_t skill_id, Point<int16_t> target);
        /// Present server-resolved damage lines on one mob with the skill's hit effect.
        void show_hit(int32_t attacker, int32_t oid, const std::vector<std::pair<int32_t, bool>>& lines, bool toleft, int32_t skill = 0);
        /// Present another character's server-timed skill attack pose.
        void show_attack(int32_t cid, int32_t skillid, int8_t level, uint8_t speed, const std::string& action);
        /// Present one server projectile flight; its damage arrives separately.
        void show_flight(int32_t owner, int32_t skillid, int32_t bulletid, int32_t target, Point<int16_t> start,
            Point<int16_t> end, bool toleft, uint16_t count, uint16_t spacing);
        bool can_use_move(int32_t move_id);
        bool can_hit(int32_t move_id, int32_t oid);
        bool can_hit_at(int32_t move_id, int32_t oid, Point<int16_t> origin);
        static bool is_movement_skill(int32_t skillid);
        // Reset transient state (e.g. on map change).
        void clear();

        // Add an attack to the attack queue.
        void push_attack(const AttackResult& attack);
        // Show a buff effect.
        void show_buff(int32_t cid, int32_t skillid, int8_t level);
        // Show a buff effect.
        void show_player_buff(int32_t skillid);

    private:
        struct DamageEffect
        {
            AttackUser user;
            DamageNumber number;
            int32_t damage;
            bool toleft;
            int32_t target_oid;
            int32_t move_id;
            // Visual-only bullets carry no damage of their own.
            bool visual = false;
        };

        struct BulletEffect
        {
            DamageEffect damageeffect;
            Bullet bullet;
            Point<int16_t> target;
        };

        void apply_attack(const AttackResult& attack);
        void apply_move(const SpecialMove& move);
        void apply_use_movement(const SpecialMove& move);
        void apply_result_movement(const SpecialMove& move, const AttackResult& result);
        void apply_rush(const AttackResult& result);
        void apply_bullet_effect(const BulletEffect& effect);
        void apply_damage_effect(const DamageEffect& effect);
        void extract_effects(const Char& user, const SpecialMove& move, const AttackResult& result);
        std::vector<DamageNumber> place_numbers(int32_t oid, const std::vector<std::pair<int32_t, bool>>& damagelines);
        const SpecialMove& get_move(int32_t move_id);

        static bool is_teleport_skill(int32_t skillid);
        bool apply_teleport(const SpecialMove& move);
        void place_teleport(Point<int16_t> target);
        // The held teleport direction as find_teleport_target reads it: horizontal first, else vertical, else facing.
        std::pair<int32_t, int32_t> teleport_direction() const;
        Point<int16_t> find_teleport_target(int16_t range);
        Point<int16_t> find_teleport_target_vertical(bool up, int16_t range);
        Point<int16_t> find_teleport_target_horizontal(int16_t range);

        Player& player;
        MapChars& chars;
        MapMobs& mobs;
        MapReactors& reactors;
        Physics& physics;

        std::unordered_map<int32_t, Skill> skills;
        RegularAttack regularattack;
        int16_t teleport_cooldown = 0;

        TimedQueue<AttackResult> attackresults;
        TimedQueue<BulletEffect> bulleteffects;
        TimedQueue<DamageEffect> damageeffects;

        std::list<BulletEffect> bullets;
        std::list<DamageNumber> damagenumbers;
    };
}
