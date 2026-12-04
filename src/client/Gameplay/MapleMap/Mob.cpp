#include "Mob.h"

#include "../Movement.h"

#include "../../Constants.h"
#include "../../Util/Misc.h"

#include "nlnx/nx.hpp"

#include <algorithm>
#include <functional>
#include "../../Net/TypedField.h"


namespace jrc
{
    Mob::Mob(int32_t        oid,
             int32_t        mid,
             int8_t         mode,
             uint8_t        stancebyte,
             uint16_t       fh,
             bool           newspawn,
             int8_t         tm,
             Point<int16_t> position)
        : LivingObject(oid, { true, false, false })
    {

        std::string strid  = string_format::extend_id(mid, 7);
        const nl::node src = nl::nx::mob[strid + ".img"];

        nl::node info = src["info"];

        level       = info["level"];
        watk        = info["PADamage"];
        matk        = info["MADamage"];
        wdef        = info["PDDamage"];
        mdef        = info["MDDamage"];
        accuracy    = info["acc"];
        avoid       = info["eva"];
        knockback   = info["pushed"];
        speed       = info["speed"];
        flyspeed    = info["flySpeed"];
        touchdamage = info["bodyAttack"].get_bool();
        undead      = info["undead"].get_bool();
        noflip      = info["noFlip"].get_bool();
        notattack   = info["notAttack"].get_bool();
        auto resolve_mob_node = [](std::string rawid) -> nl::node {
            auto try_node = [](const std::string& candidate) -> nl::node {
                if (candidate.empty())
                {
                    return {};
                }

                return nl::nx::mob[candidate + ".img"];
            };

            if (rawid.size() > 4 && rawid.substr(rawid.size() - 4) == ".img")
            {
                rawid = rawid.substr(0, rawid.size() - 4);
            }

            nl::node resolved = try_node(rawid);
            if (resolved)
            {
                return resolved;
            }

            size_t first_non_zero = rawid.find_first_not_of('0');
            std::string trimmed = first_non_zero == std::string::npos ? std::string() : rawid.substr(first_non_zero);
            resolved = try_node(trimmed);
            if (resolved)
            {
                return resolved;
            }

            int64_t numeric = 0;
            try
            {
                std::string numeric_source = trimmed.empty() ? rawid : trimmed;
                numeric = std::stoll(numeric_source);
            }
            catch (...)
            {
                numeric = 0;
            }

            if (numeric > 0)
            {
                resolved = try_node(std::to_string(numeric));
                if (resolved)
                {
                    return resolved;
                }

                resolved = try_node(string_format::extend_id(static_cast<int32_t>(numeric), 7));
                if (resolved)
                {
                    return resolved;
                }
            }

            return {};
        };

        auto has_mob_animations = [](const nl::node& node) {
            return node["stand"].size() > 0 || node["move"].size() > 0 || node["fly"].size() > 0;
        };

        // Some mob entries only carry combat stats and link to another id for visuals.
        std::string linkid = info["link"].get_string();
        nl::node linksrc = resolve_mob_node(linkid);
        if (!linksrc)
        {
            int64_t linknum = info["link"].get_integer(0);
            if (linknum > 0)
            {
                linksrc = resolve_mob_node(std::to_string(linknum));
            }
        }

        nl::node animsrc = linksrc ? linksrc : src;
        if (!has_mob_animations(animsrc) && has_mob_animations(src))
        {
            animsrc = src;
        }
        animsource = animsrc;
        skills = mob_skills::load(info);

        nl::node flysrc = animsrc["fly"].size() > 0 ? animsrc["fly"] : src["fly"];
        nl::node standsrc = animsrc["stand"].size() > 0 ? animsrc["stand"] : src["stand"];
        nl::node movesrc = animsrc["move"].size() > 0 ? animsrc["move"] : src["move"];
        nl::node jumpsrc = animsrc["jump"].size() > 0 ? animsrc["jump"] : src["jump"];
        nl::node hitsrc = animsrc["hit1"].size() > 0 ? animsrc["hit1"] : src["hit1"];
        nl::node diesrc = animsrc["die1"].size() > 0 ? animsrc["die1"] : src["die1"];

        canfly = flysrc.size() > 0;
        canjump = jumpsrc.size() > 0;
        canmove = movesrc.size() > 0 || canfly;

        if (canfly)
        {
            animations[STAND] = flysrc;
            animations[MOVE]  = flysrc;
        }
        else
        {
            if (standsrc.size() > 0)
            {
                animations[STAND] = standsrc;
            }
            if (movesrc.size() > 0)
            {
                animations[MOVE] = movesrc;
            }
        }

        if (animations.find(STAND) == animations.end() && animations.find(MOVE) != animations.end())
        {
            animations[STAND] = animations[MOVE];
        }
        if (animations.find(MOVE) == animations.end() && animations.find(STAND) != animations.end())
        {
            animations[MOVE] = animations[STAND];
        }

        if (jumpsrc.size() > 0)
        {
            animations[JUMP] = jumpsrc;
        }
        if (hitsrc.size() > 0)
        {
            animations[HIT] = hitsrc;
        }
        if (diesrc.size() > 0)
        {
            animations[DIE] = diesrc;
        }

        if (animations.find(JUMP) == animations.end() && animations.find(MOVE) != animations.end())
        {
            animations[JUMP] = animations[MOVE];
        }
        if (animations.find(HIT) == animations.end() && animations.find(MOVE) != animations.end())
        {
            animations[HIT] = animations[MOVE];
        }
        if (animations.find(DIE) == animations.end() && animations.find(MOVE) != animations.end())
        {
            animations[DIE] = animations[MOVE];
        }

        name = nl::nx::string["Mob.img"][std::to_string(mid)]["name"].get_string();

        nl::node sndsrc = nl::nx::sound["Mob.img"][strid];

        hitsound = sndsrc["Damage"];
        diesound = sndsrc["Die"];

        speed += 100;
        speed *= 0.001f;

        flyspeed += 100;
        flyspeed *= 0.0005f;

        if (canfly)
        {
            phobj.type = PhysicsObject::FLYING;
        }

        id   = mid;
        team = tm;
        set_position(position);
        set_control(mode);
        phobj.fhid = fh;
        phobj.set_flag(PhysicsObject::TURNATEDGES);

        hppercent    = 0;
        dying        = false;
        dead         = false;
        fading       = false;
        this->stance = STAND;
        set_stance(stancebyte);
        flydirection = STRAIGHT;
        counter      = 0;

        namelabel = { Text::A13M, Text::CENTER, Text::WHITE, Text::NAMETAG, name };

        if (newspawn)
        {
            fadein = true;
            opacity.set(0.0f);
        }
        else
        {
            fadein = false;
            opacity.set(1.0f);
        }

        if (control && stance == Stance::STAND)
        {
            next_move();
        }
    }

    void Mob::set_stance(uint8_t stancebyte)
    {
        flip = (stancebyte % 2) == 0;
        if (!flip && stancebyte > 0)
        {
            stancebyte -= 1;
        }

        if (stancebyte < MOVE || stancebyte > DIE || (stancebyte % 2) != 0)
        {
            stancebyte = MOVE;
        }

        set_stance(static_cast<Stance>(stancebyte));
    }

    void Mob::set_stance(Stance newstance)
    {
        auto anim = animations.find(newstance);
        if (anim == animations.end())
        {
            newstance = MOVE;
            anim = animations.find(newstance);
            if (anim == animations.end())
            {
                return;
            }
        }

        if (stance != newstance)
        {
            stance = newstance;

            anim->second.reset();
        }
    }

    int8_t Mob::update(const Physics& physics)
    {
        if (!active)
        {
            return phobj.fhlayer;
        }

        bool aniend = animations.at(stance).update();
        if (aniend && stance == DIE)
        {
            dead = true;
        }

        if (fading)
        {
            opacity -= 0.025f;
            if (opacity.last() < 0.025f)
            {
                opacity.set(0.0f);
                fading = false;
                dead = true;
            }
        }
        else if (fadein)
        {
            opacity += 0.025f;
            if (opacity.last() > 0.975f)
            {
                opacity.set(1.0f);
                fadein = false;
            }
        }

        if (dead)
        {
            active = false;
            return -1;
        }

        effects.update();
        for (auto& art : buffart) art.animation.update();
        showhp.update();
        if (is_casting && casting.update())
        {
            is_casting = false;
        }

        if (!dying)
        {
            if (!canfly)
            {
                if (phobj.is_flag_not_set(PhysicsObject::TURNATEDGES))
                {
                    flip = !flip;
                    phobj.set_flag(PhysicsObject::TURNATEDGES);

                    if (stance == HIT)
                    {
                        set_stance(STAND);
                    }
                }
            }

            switch (stance)
            {
            case MOVE:
                if (canfly)
                {
                    phobj.hforce = flip ? flyspeed : -flyspeed;
                    switch (flydirection)
                    {
                    case UPWARDS:
                        phobj.vforce = -flyspeed;
                        break;
                    case DOWNWARDS:
                        phobj.vforce = flyspeed;
                        break;
                    default:
                        break;
                    }
                }
                else
                {
                    phobj.hforce = flip ? speed : -speed;
                }
                break;
            case HIT:
                if (canmove)
                {
                    double KBFORCE = phobj.onground ? 0.2 : 0.1;
                    phobj.hforce = flip ? -KBFORCE : KBFORCE;
                }
                break;
            case JUMP:
                phobj.vforce = -5.0;
                break;
            default:
                break;
            }

            physics.move_object(phobj);

            if (control)
            {
                counter++;

                bool next;
                switch (stance)
                {
                case HIT:
                    next = counter > 200;
                    break;
                case JUMP:
                    next = phobj.onground;
                    break;
                default:
                    next = aniend && counter > 200;
                    break;
                }

                if (next && !is_casting)
                {
                    next_move();
                    update_movement();
                    counter = 0;
                }
            }
        }
        else
        {
            phobj.normalize();
            physics.get_fht().update_fh(phobj);
        }

        return phobj.fhlayer;
    }

    void Mob::next_move()
    {
        if (control && cast_skill())
        {
            return;
        }

        if (canmove)
        {
            switch (stance)
            {
            case HIT:
            case STAND:
                set_stance(MOVE);
                flip = randomizer.next_bool();
                break;
            case MOVE:
            case JUMP:
                if (canjump && phobj.onground && randomizer.below(0.25f))
                {
                    set_stance(JUMP);
                }
                else
                {
                    switch (randomizer.next_int(3))
                    {
                    case 0:
                        set_stance(STAND);
                        break;
                    case 1:
                        set_stance(MOVE);
                        flip = false;
                        break;
                    case 2:
                        set_stance(MOVE);
                        flip = true;
                        break;
                    default:
                        break;
                    }
                }
                break;
            default:
                break;
            }

            if (stance == MOVE && canfly)
            {
                flydirection = randomizer.next_enum(NUM_DIRECTIONS);
            }
        }
        else
        {
            set_stance(STAND);
        }
    }

    void Mob::update_movement()
    {
        auto& field = game::TypedField::get();
        field.report_mob(oid, phobj, stance, flip);
        if (pending_skill.first)
        {
            field.request_mob_skill(oid, pending_skill.first, pending_skill.second);
            pending_skill = {};
        }
    }

    bool Mob::cast_skill()
    {
        if (pending_skill.first)
        {
            return false; // Report the last request first.
        }

        const int64_t now = mob_skills::now_ms();
        const int index = mob_skills::choose(skills, now, hppercent > 0 ? hppercent : 100,
            [this](size_t count) { return randomizer.next_int(count); });
        if (index < 0)
        {
            return false;
        }

        mob_skills::Skill& skill = skills[index];
        skill.ready_at = now + skill.interval_ms;
        pending_skill = { skill.id, skill.level };
        start_cast(skill);
        return true;
    }

    void Mob::start_cast(const mob_skills::Skill& skill)
    {
        set_stance(STAND);
        counter = 0;
        nl::node source = animsource["skill" + std::to_string(skill.action)];
        if (source.size() > 0)
        {
            casting = source;
            is_casting = true;
        }

        nl::node effect = mob_skills::level_node(skill.id, skill.level)["effect"];
        if (effect.size() > 0)
        {
            show_effect(effect, 0, 1, flip);
        }
    }

    void Mob::show_skill(int32_t skill_id, int32_t level)
    {
        if (control || is_casting || !is_alive())
        {
            return; // A controller plays its own cast.
        }

        auto known = std::find_if(skills.begin(), skills.end(), [&](const mob_skills::Skill& skill) {
            return skill.id == skill_id && skill.level == level;
        });
        mob_skills::Skill shown = known != skills.end() ? *known : mob_skills::Skill{};
        shown.id = skill_id;
        shown.level = level;
        start_cast(shown);
    }

    void Mob::draw(double viewx, double viewy, float alpha) const
    {
        Point<int16_t> absp    = phobj.get_absolute(viewx, viewy, alpha);
        Point<int16_t> headpos = get_head_position(absp);

        effects.drawbelow(absp, alpha);

        if (!dead)
        {
            float interopc = opacity.get(alpha);

            (is_casting ? casting : animations.at(stance)).draw(
                DrawArgument(absp, flip && !noflip, interopc),
                alpha
            );

            for (const auto& art : buffart)
            {
                const auto at = art.anchor == HEAD ? headpos : art.anchor == BODY ? get_body_position(absp) : absp;
                art.animation.draw(DrawArgument(at, flip && !noflip), alpha);
            }

            if (showhp)
            {
                namelabel.draw(absp);

                if (!dying && hppercent > 0)
                {
                    hpbar.draw(headpos, hppercent);
                }
            }
        }

        effects.drawabove(absp, alpha);
    }

    void Mob::set_control(int8_t mode)
    {
        control = mode > 0;
        aggro   = mode == 2;
    }

    void Mob::send_movement(Point<int16_t> start, std::vector<Movement>&& in_movements)
    {
        if (control || !is_alive())
        {
            return;
        }

        set_position(start);

        movements = std::forward<decltype(in_movements)>(in_movements);

        if (movements.empty())
        {
            return;
        }

        const Movement& lastmove = movements.front();

        uint8_t laststance = lastmove.newstate;
        set_stance(laststance);

        phobj.fhid = lastmove.fh;
    }

    Rectangle<int16_t> Mob::get_bounds(Point<int16_t> position) const
    {
        Rectangle<int16_t> bounds = animations.at(stance).get_bounds();
        if (flip && !noflip)
        {
            bounds = {
                static_cast<int16_t>(-bounds.r()),
                static_cast<int16_t>(-bounds.l()),
                bounds.t(),
                bounds.b()
            };
        }

        bounds.shift(position);
        return bounds;
    }

    Point<int16_t> Mob::get_body_position(Point<int16_t> position) const
    {
        // The NX "head" marker is appropriate for overhead UI, but combat
        // impacts read better when they track the sprite's occupied bounds.
        Rectangle<int16_t> bounds = get_bounds(position);
        if (bounds.straight())
        {
            return get_head_position(position);
        }

        int32_t center_x = static_cast<int32_t>(bounds.l()) + bounds.r();
        int32_t center_y = static_cast<int32_t>(bounds.t()) + bounds.b();
        return {
            static_cast<int16_t>(center_x / 2),
            static_cast<int16_t>(center_y / 2)
        };
    }

    Point<int16_t> Mob::get_head_position(Point<int16_t> position) const
    {
        Point<int16_t> head = animations.at(stance).get_head();
        position.shift_x((flip && !noflip) ? -head.x() : head.x());
        position.shift_y(head.y());

        return position;
    }

    void Mob::kill(int8_t animation)
    {
        switch (animation)
        {
        case 0:
            active = false;
            break;
        case 1:
            apply_death();
            break;
        case 2:
            fading = true;
            dying = true;
            break;
        default:
            break;
        }
    }

    void Mob::show_hp(int8_t percent, uint16_t playerlevel)
    {
        if (hppercent == 0)
        {
            int16_t delta = playerlevel - level;
            if (delta > 9)
            {
                namelabel.change_color(Text::YELLOW);
            }
            else if (delta < -9)
            {
                namelabel.change_color(Text::RED);
            }
        }

        if (percent > 100)
        {
            percent = 100;
        }
        else if (percent < 0)
        {
            percent = 0;
        }
        hppercent = percent;
        showhp.set_for(2000);
    }

    void Mob::show_effect(const Animation& animation, int8_t pos, int8_t z, bool f)
    {
        if (!active)
        {
            return;
        }

        Point<int16_t> shift;
        switch (pos)
        {
        case 0:
            shift = get_body_position({});
            break;
        case 1:
            break;
        case 2:
            break;
        case 3:
            break;
        case 4:
            break;
        default:
            break;
        }
        effects.add(animation, { shift, f }, z);
    }

    float Mob::calculate_hitchance(int16_t leveldelta, int32_t player_accuracy) const
    {
        auto faccuracy = static_cast<float>(player_accuracy);
        float hitchance = faccuracy / (((1.84f + 0.07f * leveldelta) * avoid) + 1.0f);
        if (hitchance < 0.01f)
        {
            hitchance = 0.01f;
        }

        return hitchance;
    }

    double Mob::calculate_mindamage(int16_t leveldelta, double damage, bool magic) const
    {
        double mindamage = magic ?
            damage - (1 + 0.01 * leveldelta) * mdef * 0.6 :
            damage * (1 - 0.01 * leveldelta) - wdef * 0.6;

        return mindamage < 1.0 ? 1.0 : mindamage;
    }

    double Mob::calculate_maxdamage(int16_t leveldelta, double damage, bool magic) const
    {
        double maxdamage = magic ?
            damage - (1 + 0.01 * leveldelta) * mdef * 0.5 :
            damage * (1 - 0.01 * leveldelta) - wdef * 0.5;

        return maxdamage < 1.0 ? 1.0 : maxdamage;
    }

    std::vector<std::pair<int32_t, bool>> Mob::calculate_damage(const Attack& attack)
    {
        double mindamage;
        double maxdamage;
        float hitchance;
        float critical;
        int16_t leveldelta = level - attack.playerlevel;
        if (leveldelta < 0)
        {
            leveldelta = 0;
        }

        Attack::DamageType damagetype = attack.damagetype;
        switch (damagetype)
        {
        case Attack::DMG_WEAPON:
        case Attack::DMG_MAGIC:
            mindamage = calculate_mindamage(leveldelta, attack.mindamage, damagetype == Attack::DMG_MAGIC);
            maxdamage = calculate_maxdamage(leveldelta, attack.maxdamage, damagetype == Attack::DMG_MAGIC);
            hitchance = calculate_hitchance(leveldelta, attack.accuracy);
            critical  = attack.critical;
            break;
        case Attack::DMG_FIXED:
            mindamage = attack.fixdamage;
            maxdamage = attack.fixdamage;
            hitchance = 1.0f;
            critical  = 0.0f;
            break;
        }

        std::vector<std::pair<int32_t, bool>> result(attack.hitcount);
        std::generate(result.begin(), result.end(), [&](){
            return next_damage(mindamage, maxdamage, hitchance, critical);
        });

        update_movement();

        return result;
    }

    std::pair<int32_t, bool> Mob::next_damage(double mindamage, double maxdamage, float hitchance, float critical) const
    {
        bool hit = randomizer.below(hitchance);
        if (!hit)
        {
            return { 0, false };
        }

        constexpr double DAMAGECAP = 999999.0;

        double damage = randomizer.next_real(mindamage, maxdamage);
        bool iscritical = randomizer.below(critical);
        if (iscritical)
        {
            damage *= 1.5;
        }

        if (damage < 1)
        {
            damage = 1;
        }
        else if (damage > DAMAGECAP)
        {
            damage = DAMAGECAP;
        }

        auto intdamage = static_cast<int32_t>(damage);
        return { intdamage, iscritical };
    }

    void Mob::apply_damage(int32_t damage, bool toleft)
    {
        hitsound.play();

        if (dying && stance != DIE)
        {
            apply_death();
        }
        else if (control && is_alive() && damage >= knockback)
        {
            flip = toleft;
            counter = 170;
            set_stance(HIT);

            update_movement();
        }
    }

    void Mob::set_buffs(std::vector<mob_buffs::Buff> next)
    {
        std::vector<BuffArt> shown;
        for (const auto& buff : next)
        {
            const auto same = [&](const BuffArt& a) { return a.skill_id == buff.skill_id; };
            if (std::any_of(shown.begin(), shown.end(), same)) continue; // One art per skill.
            const auto kept = std::find_if(buffart.begin(), buffart.end(), same);
            if (kept != buffart.end())
            {
                shown.push_back(std::move(*kept));
                continue;
            }
            const auto learned = std::find_if(skills.begin(), skills.end(), [&](const mob_skills::Skill& s) { return s.id == buff.skill_id; });
            const nl::node art = mob_buffs::art(buff.skill_id, learned != skills.end() ? learned->level : 1);
            if (!art) continue;
            const Anchor anchor = art["icon"].get_integer() == 1 ? HEAD : art["pos"].get_integer() == 2 ? BODY : FEET;
            shown.push_back({buff.skill_id, Animation(art), anchor});
        }
        buffs = std::move(next);
        buffart = std::move(shown);
    }

    void Mob::show_summon(int32_t summon_effect)
    {
        const nl::node art = nl::nx::effect["Summon.img"][std::to_string(summon_effect)];
        if (summon_effect > 0 && art.size() > 0)
        {
            effects.add(Animation(art), {Point<int16_t>{}, false}, 1);
        }
    }

    MobAttack Mob::create_touch_attack() const
    {
        if (!touchdamage)
        {
            return {};
        }

        const int32_t maxattack = mob_buffs::touch_attack(watk, buffs);
        auto minattack = static_cast<int32_t>(maxattack * 0.8f);
        int32_t attack = randomizer.next_int(minattack, maxattack);
        return { attack, get_position(), id, oid };
    }

    void Mob::apply_death()
    {
        is_casting = false;
        set_stance(DIE);
        diesound.play();
        dying = true;
    }

    bool Mob::is_alive() const
    {
        return active && !dying;
    }

    bool Mob::is_in_range(const Rectangle<int16_t>& range) const
    {
        if (!active)
        {
            return false;
        }

        Rectangle<int16_t> bounds = animations.at(stance).get_bounds();
        bounds.shift(get_position());
        return range.overlaps(bounds);
    }

    Point<int16_t> Mob::get_body_position() const
    {
        Point<int16_t> position = get_position();
        return get_body_position(position);
    }

    Point<int16_t> Mob::get_head_position() const
    {
        Point<int16_t> position = get_position();
        return get_head_position(position);
    }
}
