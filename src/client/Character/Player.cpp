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
#include "Player.h"
#include "PlayerStates.h"

#include "../Constants.h"
#include "../Data/SkillData.h"
#include "../Data/EquipData.h"
#include "../Data/WeaponData.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIStatsInfo.h"
#include "../IO/UITypes/UINotice.h"
#include "../Net/Packets/GameplayPackets.h"
#include "../Net/Seating.h"
#include "../Net/InventoryCommands.h"
#include "../Net/Packets/PlayerPackets.h"
#ifdef KITTY_TYPED_GAME
#include "../Net/TypedField.h"
#endif

#include <algorithm>

namespace jrc
{
    const PlayerNullState nullstate;

    const PlayerState* get_state(Char::State state)
    {
        static PlayerStandState standing;
        static PlayerWalkState walking;
        static PlayerFallState falling;
        static PlayerProneState lying;
        static PlayerClimbState climbing;
        static PlayerSitState sitting;
        static PlayerFlyState flying;

        switch (state)
        {
        case Char::STAND:
            return &standing;
        case Char::WALK:
            return &walking;
        case Char::FALL:
            return &falling;
        case Char::PRONE:
            return &lying;
        case Char::LADDER:
        case Char::ROPE:
            return &climbing;
        case Char::SIT:
            return &sitting;
        case Char::SWIM:
            return &flying;
        default:
            return nullptr;
        }
    }

    Player::Player(const CharEntry& entry)
        : Char(entry.cid, entry.look, entry.stats.name), stats(entry.stats),
          female(entry.look.female)
    {
        attacking  = false;
        underwater = false;

        set_state(STAND);
        set_direction(false);
    }

    Player::Player()
        : Char(0, {}, ""), female(false) {}

    void Player::respawn(Point<int16_t> pos, bool uw)
    {
        summons.clear();
        recovery_clock.reset();
        set_position(pos.x(), pos.y());
        underwater = uw;
        keysdown.clear();
        attacking = false;
        ladder = nullptr;
        phobj.type = PhysicsObject::NORMAL;
        phobj.clear_flags();
        phobj.hspeed = 0.0;
        phobj.vspeed = 0.0;
        phobj.hforce = 0.0;
        phobj.vforce = 0.0;
        phobj.hacc = 0.0;
        phobj.vacc = 0.0;
        nullstate.update_state(*this);
    }

    void Player::send_action(KeyAction::Id action, bool down)
    {
        if (state == DIED)
        {
            return;
        }

        const PlayerState* pst = get_state(state);
        if (pst)
        {
            pst->send_action(*this, action, down);
        }
        keysdown[action] = down;
    }

    void Player::recalc_stats(bool equipchanged)
    {
        Weapon::Type weapontype = get_weapontype();

        stats.set_weapontype(weapontype);
        stats.init_totalstats();

        if (equipchanged)
        {
            inventory.recalc_stats(weapontype);
        }

        for (auto stat : Equipstat::values)
        {
            int32_t inventory_total = inventory.get_stat(stat);
            stats.add_value(stat, inventory_total);
        }

        auto passive_skills = skillbook.collect_passives();
        for (auto& passive : passive_skills)
        {
            int32_t skill_id = passive.first;
            int32_t skill_level = passive.second;

            passive_buffs.apply_buff(stats, skill_id, skill_level);
        }

        for (const Buff& buff : buffs.values())
        {
            active_buffs.apply_buff(stats, buff.stat, buff.value);
        }

        stats.close_totalstats();

        if (auto statsinfo = UI::get().get_element<UIStatsinfo>())
        {
            statsinfo->update_all_stats();
        }
    }

    void Player::change_equip(int16_t slot)
    {
        const int16_t base_slot = slot > 100 ? slot - 100 : slot;
        if (base_slot <= 0 || base_slot >= Equipslot::LENGTH)
            return;
        const auto type = static_cast<Equipslot::Id>(base_slot);
        // Cash equipment covers the normal slot and removing it reveals the underlying item.
        int32_t itemid = inventory.get_item_id(InventoryType::EQUIPPED, base_slot + 100);
        if (!itemid)
            itemid = inventory.get_item_id(InventoryType::EQUIPPED, base_slot);
        if (itemid)
            look.add_equip(itemid);
        else
            look.remove_equip(type);
    }

    void Player::refresh_equips()
    {
        for (auto slot : Equipslot::values)
            if (slot != Equipslot::NONE && slot != Equipslot::TOP_DEFAULT && slot != Equipslot::BOTTOM_DEFAULT)
                change_equip(slot);
    }

    void Player::equip_item(int16_t slot, Equipslot::Id destination) const
    {
        const int32_t itemid = inventory.get_item_id(InventoryType::EQUIP, slot);
        if (slot <= 0 || itemid == 0 || destination == Equipslot::NONE)
            return;

        const EquipData& data = EquipData::get(itemid);
        if (!data.can_equip(stats))
        {
            UI::get().emplace<UIOk>("You do not meet the requirements to equip this item.", []() {});
            return;
        }

        // Use the live inventory and stats for every input path, including swaps.
        inventory_commands::equip(slot, destination, inventory.is_cash(InventoryType::EQUIP, slot));
    }

    void Player::use_item(int32_t itemid)
    {
        InventoryType::Id type = InventoryType::by_item_id(itemid);
        if (int16_t slot = inventory.find_item(type, itemid))
        {
            switch (type)
            {
            case InventoryType::USE:
                inventory_commands::use(slot, itemid);
                break;
            case InventoryType::SETUP:
                seating::chair(itemid);
                break;
            default:
                return;
            }
        }
    }

    void Player::draw(Layer::Id layer, double viewx, double viewy, float alpha) const
    {
        if (layer == get_layer())
        {
            Char::draw(viewx, viewy, alpha);
        }
    }

    void Player::draw(double viewx, double viewy, float alpha) const
    {
        Char::draw(viewx, viewy, alpha);
    }

    void Player::update_recovery()
    {
        const Job& job = stats.get_job();
        const bool warrior = job.can_use(1000000);
        const bool thief = job.can_use(4100002) || job.can_use(4200001);
        const int32_t endurance = job.can_use(4100002) ? 4100002 :
            job.can_use(4200001) ? 4200001 : 1000002;
        const int32_t endurance_level = get_skilllevel(endurance);
        int32_t endurance_hp = 0, endurance_mp = 0, endurance_time = 0;
        if (endurance_level > 0)
        {
            const auto& endurance_stats = SkillData::get(endurance).get_stats(endurance_level);
            endurance_hp = endurance_stats.hp;
            endurance_mp = endurance_stats.mp;
            endurance_time = endurance_stats.time;
        }
        const bool resting = !is_dead() && !attacking && !look.is_alerted();
        const bool enduring = ladder && endurance_level > 0 && endurance_time > 0;
        const uint32_t interval = enduring ? endurance_time * 1000u :
            warrior && get_skilllevel(1000000) > 0 ? 5000u : 10000u;
        const int32_t current_hp = stats.get_stat(Maplestat::HP);
        const int32_t current_mp = stats.get_stat(Maplestat::MP);
        const int32_t max_hp = stats.get_total(Equipstat::HP);
        const int32_t max_mp = stats.get_total(Equipstat::MP);
        if (recovery_clock.update(Constants::TIMESTEP, resting,
            current_hp < max_hp || current_mp < max_mp, interval))
        {
            int32_t hp_bonus = 0;
            int32_t mp_bonus = 0;
            if (warrior)
            {
                const int32_t level = get_skilllevel(1000000);
                if (level > 0) hp_bonus += SkillData::get(1000000).get_stats(level).hp;
            }
            if (thief && endurance_level > 0)
            {
                hp_bonus += endurance_hp;
                mp_bonus += endurance_mp;
            }
            if (job.can_use(2000000))
                mp_bonus += get_skilllevel(2000000) * get_level() / 10;
            for (int32_t skill : {1110000, 11110000, 1210000})
            {
                const int32_t level = get_skilllevel(skill);
                if (level > 0 && job.can_use(skill))
                    mp_bonus += SkillData::get(skill).get_stats(level).mp;
            }

            float rate = recovery_rate;
            if (recovery_rate > 1.0f)
            {
                const int32_t overall = inventory.get_item_id(InventoryType::EQUIPPED, Equipslot::TOP);
                if (overall && EquipData::get(overall).get_type() == "OVERALL")
                    rate *= EquipData::get(overall).get_recovery();
            }
            const bool sitting = state == SIT;
            const int16_t hp = recovery_gain(10, hp_bonus, rate, current_hp, max_hp, sitting);
            const int16_t mp = recovery_gain(3, mp_bonus, rate, current_mp, max_mp, sitting);
            if (hp == 0 && mp == 0)
                return;
            const uint8_t flags = (enduring ? 1 : 0) | (sitting ? 2 : 0);
            HealOverTimePacket(hp, mp, flags).dispatch();
        }
    }

    int8_t Player::update(const Physics& physics)
    {
        update_recovery();
        if (state == DIED)
        {
            Char::update(physics, 1.0f);
        }
        else
        {
            const PlayerState* pst = get_state(state);
            if (pst)
            {
                pst->update(*this);
                physics.move_object(phobj);

                bool aniend = Char::update(physics, get_stancespeed());
                if (aniend && attacking)
                {
                    attacking = false;
                    nullstate.update_state(*this);
                }
                else
                {
                    pst->update_state(*this);
                }
            }
        }

#ifdef KITTY_TYPED_GAME
        game::TypedField::get().report(phobj, state, flip, ladder ? ladder->get_id() : 0, underwater);
#else
        uint8_t stancebyte = Movement::stance_byte(state, flip);
        Movement newmove(phobj, stancebyte);
        bool needupdate = lastmove.hasmoved(newmove);
        if (needupdate)
        {
            MovePlayerPacket(newmove).dispatch();
            lastmove = newmove;
        }
#endif

        return get_layer();
    }

    int8_t Player::get_integer_attackspeed() const
    {
        int32_t weapon_id = look.get_equips().get_weapon();
        if (weapon_id <= 0)
        {
            return 0;
        }

        const WeaponData& weapon = WeaponData::get(weapon_id);

        int8_t base_speed = stats.get_attackspeed();
        int8_t weapon_speed = weapon.get_speed();
        return base_speed + weapon_speed;
    }

    void Player::set_direction(bool flipped)
    {
        if (!attacking)
        {
            Char::set_direction(flipped);
        }
    }

    void Player::set_state(State st)
    {
        if (!attacking)
        {
            Char::set_state(st);

            const PlayerState* pst = get_state(st);
            if (pst)
            {
                pst->initialize(*this);
            }
        }
    }

    bool Player::is_attacking() const
    {
        return attacking;
    }

    bool Player::can_attack() const
    {
        return !attacking && !is_dead() && !is_climbing() && !is_sitting() && look.get_equips().has_weapon();
    }

    SpecialMove::ForbidReason Player::can_use(const SpecialMove& move) const
    {
        if (is_dead())
        {
            return SpecialMove::FBR_OTHER;
        }

        if (move.is_skill() && state == PRONE)
        {
            return SpecialMove::FBR_OTHER;
        }

        if (move.is_attack() && (state == LADDER || state == ROPE))
        {
            return SpecialMove::FBR_OTHER;
        }

        if (has_cooldown(move.get_id()))
        {
            return SpecialMove::FBR_COOLDOWN;
        }

        int32_t level       = skillbook.get_level(move.get_id());
        Weapon::Type weapon = get_weapontype();
        const Job& job      = stats.get_job();
        uint16_t hp         = stats.get_stat(Maplestat::HP);
        uint16_t mp         = stats.get_stat(Maplestat::MP);
        uint16_t bullets    = inventory.get_bulletcount();

        return move.can_use(level, weapon, job, hp, mp, bullets);
    }

    Attack Player::prepare_attack(bool skill) const
    {
        Attack::Type attacktype;
        bool degenerate;
        if (state == PRONE)
        {
            degenerate = true;
            attacktype = Attack::CLOSE;
        }
        else
        {
            Weapon::Type weapontype = get_weapontype();
            switch (weapontype)
            {
            case Weapon::BOW:
            case Weapon::CROSSBOW:
            case Weapon::CLAW:
            case Weapon::GUN:
                degenerate = !inventory.has_projectile();
                attacktype = degenerate ? Attack::CLOSE : Attack::RANGED;
                break;
            case Weapon::WAND:
            case Weapon::STAFF:
                degenerate = !skill;
                attacktype = degenerate ? Attack::CLOSE : Attack::MAGIC;
                break;
            default:
                attacktype = Attack::CLOSE;
                degenerate = false;
            }
        }

        Attack attack;
        attack.type      = attacktype;
        attack.mindamage = stats.get_mindamage();
        attack.maxdamage = stats.get_maxdamage();
        if (degenerate)
        {
            attack.mindamage /= 10;
            attack.maxdamage /= 10;
        }
        attack.critical    = stats.get_critical();
        attack.ignoredef   = stats.get_ignoredef();
        attack.accuracy    = stats.get_total(Equipstat::ACC);
        attack.playerlevel = stats.get_stat(Maplestat::LEVEL);
        attack.range       = stats.get_range();
        attack.bullet      = inventory.get_bulletid();
        attack.origin      = get_position();
        attack.toleft      = !flip;
        attack.speed       = static_cast<uint8_t>(get_integer_attackspeed());

        return attack;
    }

    void Player::rush(double targetx)
    {
        if (phobj.onground)
        {
            uint16_t delay = get_attackdelay(1);
            phobj.movexuntil(targetx, delay);
            phobj.set_flag(PhysicsObject::TURNATEDGES);
        }
    }

    bool Player::is_hidden() const
    {
        return gm_hidden || has_buff(Buffstat::DARKSIGHT);
    }

    void Player::set_gm_hidden(bool hidden)
    {
        gm_hidden = hidden;
    }

    bool Player::is_invincible() const
    {
        if (state == DIED)
        {
            return true;
        }

        if (is_hidden())
        {
            return true;
        }

        return Char::is_invincible();
    }

    MobAttackResult Player::damage(const MobAttack& attack)
    {
        int32_t damage = stats.calculate_damage(attack.watk);
        show_damage(damage);

        bool fromleft = attack.origin.x() > phobj.get_x();

        bool missed = damage <= 0;
        bool immovable = ladder || state == DIED;
        bool knockback = !missed && !immovable;
        if (knockback && randomizer.above(stats.get_stance()))
        {
            phobj.hspeed = fromleft ? -1.5 : 1.5;
            phobj.vforce -= 3.5;
        }

        uint8_t direction = fromleft ? 0 : 1;
        return { attack, damage, direction };
    }

    void Player::die()
    {
        if (state == DIED)
        {
            return;
        }

        keysdown.clear();
        attacking = false;
        ladder = nullptr;

        // Freeze the player immediately so no stale movement or key state leaks
        // through while waiting for the server-driven respawn.
        phobj.type = PhysicsObject::FIXATED;
        phobj.clear_flags();
        phobj.hspeed = 0.0;
        phobj.vspeed = 0.0;
        phobj.hforce = 0.0;
        phobj.vforce = 0.0;
        phobj.hacc = 0.0;
        phobj.vacc = 0.0;

        set_state(DIED);
    }

    void Player::revive()
    {
        if (state != DIED)
        {
            return;
        }

        phobj.type = PhysicsObject::NORMAL;
        phobj.clear_flags();
        nullstate.update_state(*this);
    }

    bool Player::is_dead() const
    {
        return state == DIED;
    }

    void Player::give_buff(Buff buff)
    {
        buffs[buff.stat] = buff;
    }

    void Player::cancel_buff(Buffstat::Id stat)
    {
        buffs[stat] = {};
    }

    bool Player::has_buff(Buffstat::Id stat) const
    {
        return buffs[stat].value > 0;
    }

    bool Player::has_active_skill(int32_t skillid) const
    {
        for (const Buff& buff : buffs.values())
            if (buff.skillid == skillid)
                return true;
        for (const auto& summon : summons)
            if (summon.second == skillid)
                return true;
        return false;
    }

    void Player::add_summon(int32_t oid, int32_t skillid)
    {
        summons[oid] = skillid;
    }

    void Player::remove_summon(int32_t oid)
    {
        auto found = summons.find(oid);
        if (found == summons.end())
            return;
        const int32_t skillid = found->second;
        summons.erase(found);
        for (Buff& buff : buffs.values())
            if (buff.skillid == skillid && (buff.stat == Buffstat::SUMMON || buff.stat == Buffstat::PUPPET))
                buff = {};
    }

    void Player::change_skill(int32_t skill_id, int32_t skill_level,
        int32_t masterlevel, int64_t expiration) {

        int32_t old_level = skillbook.get_level(skill_id);
        skillbook.set_skill(skill_id, skill_level, masterlevel, expiration);

        if (old_level != skill_level)
        {
            recalc_stats(false);
        }
    }

    void Player::add_cooldown(int32_t skill_id, int32_t cooltime)
    {
        if (cooltime <= 0)
            cooldowns.erase(skill_id);
        else
            cooldowns[skill_id] = std::chrono::steady_clock::now() + std::chrono::seconds(cooltime);
    }

    bool Player::has_cooldown(int32_t skill_id) const
    {
        return cooldown_seconds(skill_id) > 0;
    }

    int32_t Player::cooldown_seconds(int32_t skill_id) const
    {
        auto iter = cooldowns.find(skill_id);
        if (iter == cooldowns.end()) return 0;
        const auto remaining = iter->second - std::chrono::steady_clock::now();
        return remaining > std::chrono::steady_clock::duration::zero() ?
            std::chrono::ceil<std::chrono::seconds>(remaining).count() : 0;
    }

    void Player::change_level(uint16_t level)
    {
        uint16_t oldlevel = get_level();
        if (level > oldlevel)
        {
            show_effect_id(CharEffect::LEVELUP);
        }
        stats.set_stat(Maplestat::LEVEL, level);
    }

    uint16_t Player::get_level() const
    {
        return stats.get_stat(Maplestat::LEVEL);
    }

    bool Player::is_female() const
    {
        return female;
    }

    int32_t Player::get_skilllevel(int32_t skillid) const
    {
        return skillbook.get_level(skillid);
    }

    void Player::change_job(uint16_t jobid)
    {
        show_effect_id(CharEffect::JOBCHANGE);
        stats.change_job(jobid);
    }

    void Player::set_seat(Optional<const Seat> seat)
    {
        if (seat)
        {
            set_position(seat->getpos());
            set_state(Char::SIT);
        }
    }

    void Player::set_ladder(Optional<const Ladder> ldr)
    {
        ladder = ldr;

        if (ladder)
        {
            phobj.set_x(ldr->get_x());
            phobj.hspeed  = 0.0;
            phobj.vspeed  = 0.0;
            phobj.fhlayer = 7;
            set_state(ldr->is_ladder() ? Char::LADDER : Char::ROPE);
            set_direction(false);
        }
    }

    void Player::set_recovery_rate(float rate)
    {
        recovery_rate = rate;
        recovery_clock.reset();
    }

    float Player::get_walkforce() const
    {
        return 0.05f + 0.11f * static_cast<float>(stats.get_total(Equipstat::SPEED)) / 100;
    }

    float Player::get_jumpforce() const
    {
        return 1.0f + 3.5f * static_cast<float>(stats.get_total(Equipstat::JUMP)) / 100;
    }

    float Player::get_climbforce() const
    {
        return static_cast<float>(stats.get_total(Equipstat::SPEED)) / 100;
    }

    float Player::get_flyforce() const
    {
        return 0.25f;
    }

    bool Player::is_underwater() const
    {
        return underwater;
    }

    bool Player::is_key_down(KeyAction::Id action) const
    {
        return keysdown.count(action) ? keysdown.at(action) : false;
    }

    CharStats& Player::get_stats()
    {
        return stats;
    }

    const CharStats& Player::get_stats() const
    {
        return stats;
    }

    Inventory& Player::get_inventory()
    {
        return inventory;
    }

    const Inventory& Player::get_inventory() const
    {
        return inventory;
    }

    Skillbook& Player::get_skills()
    {
        return skillbook;
    }

    Questlog& Player::get_quests()
    {
        return questlog;
    }

    const Questlog& Player::get_quests() const
    {
        return questlog;
    }

    Telerock& Player::get_telerock()
    {
        return telerock;
    }

    Monsterbook& Player::get_monsterbook()
    {
        return monsterbook;
    }

    Optional<const Ladder> Player::get_ladder() const
    {
        return ladder;
    }
}
