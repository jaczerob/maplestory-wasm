#include "Char.h"

#include <algorithm>
#include <math.h>

#include "../Constants.h"
#include "../Data/WeaponData.h"
#include "../Gameplay/Movement.h"
#include "../Util/Misc.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

namespace jrc
{
    namespace
    {
        // The guild tag's offset below the name tag and its emblem's square side (D14).
        constexpr int16_t GUILD_TAG_OFFSET = 16, GUILD_MARK_SIZE = 14;
    }

    Char::Char(int32_t o, const CharLook& lk, const std::string& name)
        : LivingObject(o, { false, true, true }),
          look(lk),
          namelabel({ Text::A13M, Text::CENTER, Text::WHITE, Text::NAMETAG, name }),
          partyhp(-1),
          partymaxhp(0) {}

    void Char::draw(double viewx, double viewy, float alpha) const
    {
        Point<int16_t> absp = phobj.get_absolute(viewx, viewy, alpha);

        effects.drawbelow(absp, alpha);

        const bool seated = is_sitting();
        if (seated)
        {
            chair.draw(false, absp, flip, alpha);
        }

        // A mount moves its rider's navel onto its own.
        const Point<int16_t> ridep = absp + mount.seat(look.get_navel(), flip);
        mount.draw(false, absp, flip);

        Color color;
        if (invincible)
        {
            float phi = invincible.alpha() * 30;
            float rgb = 0.9f - 0.5f * std::abs(sinf(phi));
            color = { rgb, rgb, rgb, 1.0f };
        }
        else if (is_hidden())
        {
            color = { 1.0f, 1.0f, 1.0f, 0.4f };
        }
        else
        {
            color = Color::WHITE;
        }
        if (morph)
        {
            morph.draw(DrawArgument(absp, color) + DrawArgument(flip), alpha);
        }
        else
        {
            look.draw({ ridep, color }, alpha);
            afterimage.draw(look.get_frame(), { ridep, flip }, alpha);
        }

        mount.draw(true, absp, flip);

        if (seated)
        {
            chair.draw(true, absp, flip, alpha);
        }

        if (ironbody && !morph)
        {
            float ibalpha = ironbody.alpha();
            float scale   = 1.0f + ibalpha;
            float opacity = 1.0f - ibalpha;
            look.draw({ ridep, scale, scale, opacity }, alpha);
        }

        for (auto& pet : pets)
        {
            if (pet.get_itemid())
            {
                pet.draw(viewx, viewy, alpha);
            }
        }

        if (partymaxhp > 0 && partyhp >= 0)
        {
            int32_t clamped_hp = std::clamp(partyhp, 0, partymaxhp);
            int16_t hp_percent = static_cast<int16_t>((100 * clamped_hp) / partymaxhp);
            partyhpbar.draw(absp + Point<int16_t>(0, -55), hp_percent);
        }

        namelabel.draw(absp);
        if (!guild.empty())
        {
            // The tag sits one name row below; the emblem fills its height left of the text.
            const auto tag = absp + Point<int16_t>(0, GUILD_TAG_OFFSET);
            guildlabel.draw(tag);
            const auto left = static_cast<int16_t>(tag.x() - guildlabel.width() / 2 - GUILD_MARK_SIZE - 3);
            const auto top = static_cast<int16_t>(tag.y() + 2);
            guildmark.draw({left, static_cast<int16_t>(left + GUILD_MARK_SIZE), top, static_cast<int16_t>(top + GUILD_MARK_SIZE)});
        }
        chatballoon.draw(absp - Point<int16_t>(0, 85));

        effects.drawabove(absp, alpha);
        if (itemeffect_id) itemeffect.draw(DrawArgument(absp, flip), alpha);
        auras.draw(absp, alpha);

        for (auto& number : damagenumbers)
        {
            number.draw(viewx, viewy, alpha);
        }
    }

    bool Char::update(const Physics& physics, float speed)
    {
        damagenumbers.remove_if([](DamageNumber& number) {
            return number.update();
        });
        effects.update();
        if (itemeffect_id) itemeffect.update();
        auras.update();
        chair.update();
        mount.update();
        morph.update();
        chatballoon.update();
        invincible.update();
        ironbody.update();

        for (auto& pet : pets)
        {
            if (pet.get_itemid())
            {
                switch (state)
                {
                case LADDER:
                case ROPE:
                    pet.set_stance(PetLook::HANG);
                    break;
                case SWIM:
                    pet.set_stance(PetLook::FLY);
                    break;
                default:
                    if (pet.get_stance() == PetLook::HANG || pet.get_stance() == PetLook::FLY)
                        pet.set_stance(PetLook::STAND);
                }
                pet.update(physics, get_position());
            }
        }

        uint16_t stancespeed = 0;
        if (speed >= 1.0f / Constants::TIMESTEP)
        {
            stancespeed = static_cast<uint16_t>(Constants::TIMESTEP * speed);
        }
        afterimage.update(look.get_frame(), stancespeed);
        return look.update(stancespeed);
    }

    float Char::get_stancespeed() const
    {
        if (attacking)
            return get_real_attackspeed();

        switch (state)
        {
        case WALK:
            return static_cast<float>(std::abs(phobj.hspeed));
        case LADDER:
        case ROPE:
            return static_cast<float>(std::abs(phobj.vspeed));
        default:
            return 1.0f;
        }
    }

    float Char::get_real_attackspeed() const
    {
        int8_t speed = get_integer_attackspeed();
        return 1.7f - static_cast<float>(speed) / 10;
    }

    uint16_t Char::get_attackdelay(size_t no) const
    {
        uint8_t first_frame = afterimage.get_first_frame();
        uint16_t delay = look.get_attackdelay(no, first_frame);
        float fspeed = get_real_attackspeed();
        return static_cast<uint16_t>(delay / fspeed);
    }

    int8_t Char::update(const Physics& physics)
    {
        update(physics, 1.0f);
        return get_layer();
    }

    int8_t Char::get_layer() const
    {
        return is_climbing() ? 7 : phobj.fhlayer;
    }

    void Char::show_attack_effect(Animation toshow, int8_t z)
    {
        float attackspeed = get_real_attackspeed();
        effects.add(toshow, { flip }, z, attackspeed);
    }

    void Char::show_effect_id(CharEffect::Id toshow)
    {
        effects.add(
            chareffects[toshow]
        );
    }

    void Char::show_iron_body()
    {
        ironbody.set_for(500);
    }

    void Char::show_damage(int32_t damage)
    {
        int16_t start_y = phobj.get_y() - 60;
        int16_t x = phobj.get_x() - 10;
        damagenumbers.emplace_back(DamageNumber::TOPLAYER, damage, start_y, x);

        look.set_alerted(5000);
        invincible.set_for(2000);
    }

    void Char::show_heal(int32_t amount)
    {
        damagenumbers.emplace_back(DamageNumber::HEAL, amount, static_cast<int16_t>(phobj.get_y() - 60),
            static_cast<int16_t>(phobj.get_x() - 10));
    }

    void Char::set_item_effect(int32_t item_id)
    {
        itemeffect_id = item_id;
        itemeffect = item_id ? Animation(CharEffect::item_effect(item_id)) : Animation();
    }

    void Char::show_item_buff(int32_t item_id)
    {
        effects.add(Animation(CharEffect::item_buff(item_id)));
    }

    const std::string& Char::get_guild() const
    {
        return guild;
    }

    void Char::set_guild(const std::string& name, const kitty_game_v1_GuildEmblem& emblem)
    {
        guild = name;
        guildlabel = name.empty() ? Text() : Text(Text::A13M, Text::CENTER, Text::WHITE, Text::NAMETAG, name);
        guildmark = name.empty() ? GuildMark() : GuildMark(emblem);
    }

    void Char::speak(const std::string& line, uint16_t width)
    {
        chatballoon.change_text(line, width);
    }

    void Char::set_party_hp(int32_t hp, int32_t max_hp)
    {
        if (max_hp <= 0)
        {
            clear_party_hp();
            return;
        }

        partymaxhp = max_hp;
        partyhp = std::clamp(hp, 0, max_hp);
    }

    void Char::clear_party_hp()
    {
        partyhp = -1;
        partymaxhp = 0;
    }

    void Char::change_look(Maplestat::Id stat, int32_t id)
    {
        switch (stat)
        {
        case Maplestat::SKIN:
            look.set_body(id);
            break;
        case Maplestat::FACE:
            look.set_face(id);
            break;
        case Maplestat::HAIR:
            look.set_hair(id);
            break;
        default:
            break;
        }
    }

    void Char::set_state(uint8_t statebyte)
    {
        bool facing_right;
        statebyte = Movement::state_from_stance(statebyte, facing_right);
        set_direction(facing_right);

        Char::State newstate = by_value(statebyte);
        set_state(newstate);
    }

    void Char::set_chair(int32_t item_id)
    {
        if (item_id != chair.get_item_id())
        {
            chair = item_id ? Chair(item_id) : Chair();
        }
    }

    void Char::set_mount(const MountLook& ride)
    {
        const bool remount = ride.mount_id != mount.get_mount_id() || ride.saddle_id != mount.get_saddle_id();
        const bool remorph = ride.morph_id != morph.get_id();
        if (remount)
        {
            mount = ride.mount_id ? Mount(ride.mount_id, ride.saddle_id) : Mount();
        }
        if (remorph)
        {
            morph = ride.morph_id ? Morph(ride.morph_id) : Morph();
        }
        // Only the poses change; the state machine keeps its own.
        if (remount || remorph)
        {
            Char::set_state(state);
        }
    }

    void Char::set_expression(int32_t expid)
    {
        Expression::Id expression = Expression::byaction(expid);
        look.set_expression(expression);
    }

    void Char::attack(const std::string& action)
    {
        look.set_action(action);

        attacking = true;
        look.set_alerted(5000);
    }

    void Char::attack(Stance::Id stance)
    {
        look.attack(stance);

        attacking = true;
        look.set_alerted(5000);
    }

    void Char::attack(bool degenerate)
    {
        look.attack(degenerate);

        attacking = true;
        look.set_alerted(5000);
    }

    void Char::set_afterimage(int32_t skill_id)
    {
        int32_t weapon_id = look.get_equips().get_weapon();
        if (weapon_id <= 0)
            return;

        const WeaponData& weapon = WeaponData::get(weapon_id);

        std::string stance_name = Stance::names[look.get_stance()];
        int16_t weapon_level = weapon.get_equipdata().get_reqstat(Maplestat::LEVEL);
        const std::string& ai_name = weapon.get_afterimage();
        afterimage = { skill_id, ai_name, stance_name, weapon_level };
    }

    const Afterimage& Char::get_afterimage() const
    {
        return afterimage;
    }

    void Char::set_direction(bool f)
    {
        flip = f;
        look.set_direction(f);
    }

    void Char::set_state(State st)
    {
        state = st;

        Stance::Id stance = Stance::by_state(state);
        look.set_stance(mount ? Mount::rider(stance) : stance);
        mount.set_stance(stance);
        morph.set_stance(stance);
    }

    void Char::add_pet(uint8_t index, int32_t iid, const std::string& name,
        int32_t uniqueid, Point<int16_t> pos, uint8_t stance, int32_t fhid) {

        if (index > 2)
            return;

        pets[index] = PetLook(iid, name, uniqueid, pos, stance, fhid);
    }

    Optional<PetLook> Char::get_pet(uint8_t index)
    {
        if (index > 2 || !pets[index].get_itemid())
            return {};
        return pets[index];
    }

    void Char::remove_pet(uint8_t index, bool hunger)
    {
        if (index > 2)
            return;

        pets[index] = PetLook();
        if (hunger)
        {

        }
    }

    bool Char::is_invincible() const
    {
        return invincible == true;
    }

    bool Char::is_sitting() const
    {
        return state == SIT;
    }

    bool Char::is_climbing() const
    {
        return state == LADDER || state == ROPE;
    }

    bool Char::is_twohanded() const
    {
        return look.get_equips().is_twohanded();
    }

    Weapon::Type Char::get_weapontype() const
    {
        int32_t weapon_id = look.get_equips().get_weapon();
        if (weapon_id <= 0)
            return Weapon::NONE;

        return WeaponData::get(weapon_id)
            .get_type();
    }

    bool Char::getflip() const
    {
        return flip;
    }

    std::string Char::get_name() const
    {
        return namelabel.get_text();
    }

    CharLook& Char::get_look()
    {
        return look;
    }

    const CharLook& Char::get_look() const
    {
        return look;
    }

    PhysicsObject& Char::get_phobj()
    {
        return phobj;
    }


    void Char::init()
    {
        CharLook::init();

        nl::node src = nl::nx::effect["BasicEff.img"];
        for (auto iter : CharEffect::PATHS)
        {
            chareffects.emplace(iter.first, src.resolve(iter.second));
        }
    }

    EnumMap<CharEffect::Id, Animation> Char::chareffects;
}
