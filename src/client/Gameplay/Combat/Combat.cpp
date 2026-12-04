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
#include "Combat.h"

#include "../../Character/SkillId.h"
#include "../../Data/SkillData.h"
#include "../../Data/WeaponData.h"
#include "../../IO/KeyAction.h"
#include "../../IO/Messages.h"
#include "../../Net/HeldSkills.h"
#include "../../Net/Mounts.h"
#include "../../Net/PlayerSkills.h"
#include "../MapleMap/MobSkillBook.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include "../../Net/TypedField.h"
#include <cstdio>

namespace jrc
{
    namespace
    {
        // Teleport cooldown in update ticks (~44 * 8ms ≈ 350ms).
        constexpr int16_t TELEPORT_COOLDOWN_TICKS = 44;
    }

    Combat::Combat(Player& in_player,
        MapChars& in_chars, MapMobs& in_mobs, MapReactors& in_reactors,
        Physics& in_physics) :
        player(in_player),
        chars(in_chars),
        mobs(in_mobs),
        reactors(in_reactors),
        physics(in_physics),
        attackresults([&](const AttackResult& attack) {
            apply_attack(attack);
        }),
        bulleteffects([&](const BulletEffect& effect) {
            apply_bullet_effect(effect);
        }),
        damageeffects([&](const DamageEffect& effect) {
            apply_damage_effect(effect);
        }) {}

    void Combat::draw(double viewx, double viewy, float alpha) const
    {
        for (auto& be : bullets)
        {
            be.bullet.draw(viewx, viewy, alpha);
        }
        for (auto& dn : damagenumbers)
        {
            dn.draw(viewx, viewy, alpha);
        }
    }

    void Combat::update()
    {
        if (teleport_cooldown > 0)
            teleport_cooldown--;

        attackresults.update();
        bulleteffects.update();
        damageeffects.update();

        bullets.remove_if([&](BulletEffect& mb) {
            int32_t target_oid = mb.damageeffect.target_oid;
            if (mobs.contains(target_oid))
            {
                mb.target = mobs.get_mob_body_position(target_oid);
                bool apply = mb.bullet.update(mb.target);
                if (apply)
                {
                    apply_damage_effect(mb.damageeffect);
                }
                return apply;
            }
            else
            {
                return mb.bullet.update(mb.target);
            }
        });
        damagenumbers.remove_if([](DamageNumber& dn) {
            return dn.update();
        });
    }

    void Combat::clear()
    {
        teleport_cooldown = 0;
    }

    bool Combat::use_move(int32_t move_id)
    {
        // Using the riding skill again asks the typed server to end the ride.
        if (mounts::dismount(move_id))
            return true;

        if (!player.can_attack())
            return false;

        if (is_teleport_skill(move_id) && teleport_cooldown > 0)
            return false;

        const SpecialMove& move = get_move(move_id);

        SpecialMove::ForbidReason reason = player.can_use(move);
        Weapon::Type weapontype = player.get_stats().get_weapontype();
        switch (reason)
        {
        case SpecialMove::FBR_NONE:
            apply_move(move);
            return true;
        default:
            ForbidSkillMessage(reason, weapontype).drop();
            return false;
        }
    }

    bool Combat::can_use_move(int32_t move_id)
    {
        return player.can_attack() && (!is_teleport_skill(move_id) || teleport_cooldown == 0) &&
            player.can_use(get_move(move_id)) == SpecialMove::FBR_NONE;
    }

    bool Combat::can_hit(int32_t move_id, int32_t oid)
    {
        return can_hit_at(move_id, oid, player.get_position());
    }

    bool Combat::can_hit_at(int32_t move_id, int32_t oid, Point<int16_t> origin)
    {
        const SpecialMove& move = get_move(move_id);
        if (!move.is_attack())
            return false;
        Attack attack = player.prepare_attack(move.is_skill());
        attack.origin = origin;
        attack.toleft = mobs.get_mob_body_position(oid).x() < attack.origin.x();
        move.apply_stats(player, attack);
        if (attack.type == Attack::CLOSE && (move_id == 0 || SkillData::get(move_id).get_stats(player.get_skilllevel(move_id)).range.empty()))
        {
            const auto& weapon = WeaponData::get(player.get_look().get_equips().get_weapon());
            const auto level = weapon.get_equipdata().get_reqstat(Maplestat::LEVEL) / 10;
            const nl::node source = nl::nx::character["Afterimage"][weapon.get_afterimage() + ".img"][level];
            bool first = true;
            for (const nl::node stance : source)
            {
                if (!stance["lt"] || !stance["rb"])
                    continue;
                const Rectangle<int16_t> range(stance);
                // Stay inside every weapon swing's bounds before starting a random basic attack.
                attack.range = first ? range : Rectangle<int16_t>(std::max(attack.range.l(), range.l()),
                    std::min(attack.range.r(), range.r()), std::max(attack.range.t(), range.t()), std::min(attack.range.b(), range.b()));
                first = false;
            }
            if (first)
                return false;
        }
        return mobs.in_range(oid, attack);
    }

    void Combat::show_hit(int32_t attacker, int32_t oid, const std::vector<std::pair<int32_t, bool>>& lines, bool toleft, int32_t skill)
    {
        if (!mobs.contains(oid) || lines.empty())
            return;
        const Char* user = &player;
        Optional<OtherChar> other = chars.get_char(attacker);
        if (attacker != player.get_oid() && other)
            user = other.get();
        AttackUser attackuser = {user->get_skilllevel(skill), user->get_level(), user->is_twohanded(), !toleft};
        std::vector<DamageNumber> numbers = place_numbers(oid, lines);
        for (size_t i = 0; i < numbers.size(); i++)
            damageeffects.emplace(0, attackuser, numbers[i], lines[i].first, toleft, oid, skill);
    }

    void Combat::show_attack(int32_t cid, int32_t skillid, int8_t level, uint8_t speed, const std::string& action)
    {
        if (Optional<OtherChar> ouser = chars.get_char(cid))
        {
            OtherChar& user = *ouser;
            user.update_skill(skillid, level);
            user.update_speed(speed);
            get_move(skillid).apply_useeffects(user);
            user.attack(action);
            user.set_afterimage(skillid);
        }
    }

    void Combat::show_flight(int32_t owner, int32_t skillid, int32_t bulletid, int32_t target, Point<int16_t> start,
        Point<int16_t> end, bool toleft, uint16_t count, uint16_t spacing)
    {
        const Char* user = &player;
        Optional<OtherChar> other = chars.get_char(owner);
        if (owner != player.get_oid())
        {
            if (!other)
                return;
            user = other.get();
        }
        // Bullet adds its own 30 px lead and 26 px lift; the server start already includes both.
        const Point<int16_t> origin = start - Point<int16_t>(toleft ? -30 : 30, -26);
        const Point<int16_t> aim = mobs.contains(target) ? mobs.get_mob_body_position(target) : end;
        const Animation animation = get_move(skillid).get_bullet(*user, bulletid);
        for (uint16_t i = 0; i < count; i++)
        {
            DamageEffect effect{{}, {}, 0, toleft, target, skillid, true};
            bulleteffects.emplace(i * spacing, std::move(effect), Bullet{animation, origin, toleft}, aim);
        }
    }

    void Combat::apply_move(const SpecialMove& move)
    {
        if (move.is_attack())
        {
            Attack attack = player.prepare_attack(move.is_skill());
            // The server resolves targets, costs and damage; basic close swings keep their melee intent.
            std::printf("Typed attack move %d type %d\n", move.get_id(), static_cast<int>(attack.type));
            auto& field = game::TypedField::get();
            if (held_skills::held(move.get_id()) ? !field.hold(move.get_id())
                : !(move.get_id() == 0 && attack.type == Attack::CLOSE ? field.melee() : field.attack(move.get_id())))
                return;
            move.apply_useeffects(player);
            move.apply_actions(player, attack.type);
            player.set_afterimage(move.get_id());
        }
        else if (is_teleport_skill(move.get_id()))
        {
            const auto [horizontal, vertical] = teleport_direction();
            game::TypedField::get().teleport(move.get_id(), horizontal, vertical);
        }
        else
        {
            move.apply_useeffects(player);
            move.apply_actions(player, Attack::MAGIC);

            apply_use_movement(move);

            int32_t moveid = move.get_id();
            int32_t level = player.get_skills().get_level(moveid);
            player_skills::use(moveid, level);
        }
    }

    void Combat::apply_use_movement(const SpecialMove& move)
    {
        switch (move.get_id())
        {
        case SkillId::FLASH_JUMP:
            break;
        }
    }

    bool Combat::is_teleport_skill(int32_t skillid)
    {
        return skillid == SkillId::TELEPORT_FP
            || skillid == SkillId::IL_TELEPORT
            || skillid == SkillId::PRIEST_TELEPORT;
    }

    bool Combat::is_movement_skill(int32_t skillid)
    {
        return is_teleport_skill(skillid) || skillid == SkillId::FLASH_JUMP;
    }

    void Combat::place_teleport(Point<int16_t> target)
    {
        static Animation tp_effect(
            nl::nx::effect["BasicEff.img"]["Teleport"]
        );
        player.show_attack_effect(tp_effect, 0);

        player.set_position(target);
        PhysicsObject& phobj = player.get_phobj();
        phobj.hspeed = 0.0;
        phobj.vspeed = 0.0;
        phobj.fhid = 0;

        teleport_cooldown = TELEPORT_COOLDOWN_TICKS;
    }

    void Combat::teleported(int32_t skill_id, Point<int16_t> target)
    {
        const SpecialMove& move = get_move(skill_id);
        place_teleport(target);
        move.apply_useeffects(player);
        move.apply_actions(player, Attack::MAGIC);
    }

    std::pair<int32_t, int32_t> Combat::teleport_direction() const
    {
        const bool left = player.is_key_down(KeyAction::LEFT), right = player.is_key_down(KeyAction::RIGHT);
        const bool up = player.is_key_down(KeyAction::UP), down = player.is_key_down(KeyAction::DOWN);
        if (left || right || !(up || down))
            return {left ? -1 : right ? 1 : player.getflip() ? 1 : -1, 0};
        return {0, up ? -1 : 1};
    }

    void Combat::release_move(int32_t move_id)
    {
        if (held_skills::held(move_id))
            game::TypedField::get().release_hold(move_id);
    }

    void Combat::pulse_held()
    {
        auto& field = game::TypedField::get();
        const int32_t skill = field.pulse_due();
        if (skill && player.can_attack() && !use_move(skill)) // Pulses wait out the previous pose.
            field.release_hold(skill);
    }

    void Combat::show_release(int32_t skill_id)
    {
        const SpecialMove& move = get_move(skill_id);
        move.apply_useeffects(player);
        move.apply_actions(player, player.prepare_attack(true).type);
        player.set_afterimage(skill_id);
    }

    void Combat::apply_bullet_effect(const BulletEffect& effect)
    {
        bullets.push_back(effect);
        if (bullets.back().bullet.settarget(effect.target))
        {
            apply_damage_effect(effect.damageeffect);
            bullets.pop_back();
        }
    }

    void Combat::apply_damage_effect(const DamageEffect& effect)
    {
        if (effect.visual)
            return;
        Point<int16_t> body_position = mobs.get_mob_body_position(effect.target_oid);
        damagenumbers.push_back(effect.number);
        damagenumbers.back().set_x(body_position.x());

        const SpecialMove& move = get_move(effect.move_id);
        mobs.apply_damage(effect.target_oid, effect.damage, effect.toleft, effect.user, move);
    }

    void Combat::push_attack(const AttackResult& attack)
    {
        attackresults.push(400, attack);
    }

    void Combat::apply_attack(const AttackResult& attack)
    {
        if (Optional<OtherChar> ouser = chars.get_char(attack.attacker))
        {
            OtherChar& user = *ouser;
            user.update_skill(attack.skill, attack.level);
            user.update_speed(attack.speed);

            const SpecialMove& move = get_move(attack.skill);
            move.apply_useeffects(user);

            if (Stance::Id stance = Stance::by_id(attack.stance))
            {
                user.attack(stance);
            }
            else
            {
                move.apply_actions(user, attack.type);
            }

            user.set_afterimage(attack.skill);

            extract_effects(user, move, attack);
        }
    }

    void Combat::extract_effects(const Char& user, const SpecialMove& move, const AttackResult& result)
    {
        AttackUser attackuser = {
            user.get_skilllevel(move.get_id()),
            user.get_level(),
            user.is_twohanded(),
            !result.toleft
        };
        if (result.bullet)
        {
            auto bullet_delay = [&](size_t index) {
                uint16_t delay = user.get_attackdelay(index);
                if (index > 0 && delay == 0)
                {
                    // Regular ranged stances often expose only one attack frame.
                    // Add a small fallback stagger so multi-star skills remain visible.
                    delay = static_cast<uint16_t>(user.get_attackdelay(0) + index * 45);
                }
                return delay;
            };

            auto bullet_target = [](Point<int16_t> base, size_t index, size_t count) {
                int16_t spread = static_cast<int16_t>(index * 12);
                int16_t center = static_cast<int16_t>((count > 0 ? count - 1 : 0) * 6);
                return base + Point<int16_t>(0, spread - center);
            };

            for (auto& line : result.damagelines)
            {
                int32_t oid = line.first;
                if (mobs.contains(oid))
                {
                    std::vector<DamageNumber> numbers = place_numbers(oid, line.second);
                    Point<int16_t> target = mobs.get_mob_body_position(oid);

                    size_t i = 0;
                    for (auto& number : numbers)
                    {
                        DamageEffect effect{
                            attackuser,
                            number,
                            line.second[i].first,
                            result.toleft,
                            oid,
                            move.get_id()
                        };
                        Bullet bullet{
                            move.get_bullet(user, result.bullet),
                            user.get_position(),
                            result.toleft
                        };
                        bulleteffects.emplace(
                            bullet_delay(i),
                            std::move(effect),
                            bullet,
                            bullet_target(target, i, numbers.size())
                        );
                        i++;
                    }
                }
            }

            if (result.damagelines.empty())
            {
                int16_t xshift = result.toleft ? -400 : 400;
                Point<int16_t> target = user.get_position() + Point<int16_t>(xshift, -26);
                for (uint8_t i = 0; i < result.hitcount; i++)
                {
                    DamageEffect effect{
                        attackuser,
                        {},
                        0,
                        false,
                        0,
                        0
                    };
                    Bullet bullet{
                        move.get_bullet(user, result.bullet),
                        user.get_position(),
                        result.toleft
                    };
                    bulleteffects.emplace(
                        bullet_delay(i),
                        std::move(effect),
                        bullet,
                        bullet_target(target, i, result.hitcount)
                    );
                }
            }
        }
        else
        {
            for (auto& line : result.damagelines)
            {
                int32_t oid = line.first;
                if (mobs.contains(oid))
                {
                    std::vector<DamageNumber> numbers = place_numbers(oid, line.second);

                    size_t i = 0;
                    for (auto& number : numbers)
                    {
                        damageeffects.emplace(
                            user.get_attackdelay(i),
                            attackuser,
                            number,
                            line.second[i].first,
                            result.toleft,
                            oid,
                            move.get_id()
                        );

                        i++;
                    }
                }
            }
        }
    }

    std::vector<DamageNumber> Combat::place_numbers(int32_t oid, const std::vector<std::pair<int32_t, bool>>& damagelines)
    {
        std::vector<DamageNumber> numbers;
        int16_t body = mobs.get_mob_body_position(oid).y();
        for (auto& line : damagelines)
        {
            int32_t amount = line.first;
            bool critical = line.second;
            DamageNumber::Type type = critical ? DamageNumber::CRITICAL : DamageNumber::NORMAL;
            numbers.emplace_back(type, amount, body);

            body -= DamageNumber::rowheight(critical);
        }
        return numbers;
    }

    void Combat::show_buff(int32_t cid, int32_t skillid, int8_t level)
    {
        if (Optional<OtherChar> ouser = chars.get_char(cid))
        {
            OtherChar& user = *ouser;
            user.update_skill(skillid, level);

            const SpecialMove& move = get_move(skillid);
            move.apply_useeffects(user);
            move.apply_actions(user, Attack::MAGIC);
        }
    }

    void Combat::show_player_buff(int32_t skillid)
    {
        get_move(skillid)
            .apply_useeffects(player);
    }

    void Combat::show_mob_heal(int32_t oid, int32_t amount)
    {
        if (!mobs.contains(oid))
            return;

        const Point<int16_t> head = mobs.get_mob_head_position(oid);
        damagenumbers.emplace_back(DamageNumber::HEAL, amount, head.y(), head.x());
    }

    void Combat::show_affected(int32_t mob_skill_id, int32_t level)
    {
        nl::node affected = mob_skills::level_node(mob_skill_id, level)["affected"];
        if (affected.size() > 0)
            player.show_attack_effect(affected, 1);
    }

    const SpecialMove& Combat::get_move(int32_t move_id)
    {
        if (move_id == 0)
            return regularattack;

        auto iter = skills.find(move_id);
        if (iter == skills.end())
        {
            iter = skills.emplace(move_id, move_id).first;
        }
        return iter->second;
    }
}
