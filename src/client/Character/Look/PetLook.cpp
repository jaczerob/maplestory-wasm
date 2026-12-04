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
#include "PetLook.h"

#include "../../Constants.h"

#include "nlnx/nx.hpp"
#include "nlnx/node.hpp"

namespace jrc
{
    namespace
    {
        // Item.wz pet animation names by PetLook::Stance; WARP comes from PetEff.img.
        constexpr const char* STANCE_NAMES[] = {"move", "stand0", "jump", "alert", "prone", "fly", "hang"};

        nl::node pet_src(int32_t itemid)
        {
            return nl::nx::item["Pet"][std::to_string(itemid) + ".img"];
        }

        std::vector<Texture> frames(nl::node src)
        {
            std::vector<Texture> result;
            for (int frame = 0; src[std::to_string(frame)]; ++frame) result.emplace_back(src[std::to_string(frame)]);
            return result;
        }

        void draw_frame(const std::vector<Texture>& textures, int16_t frame, const DrawArgument& args)
        {
            if (!textures.empty()) textures[static_cast<size_t>(frame) % textures.size()].draw(args);
        }

        // WZ name tag text colors are ARGB; the client draws the nearer of white and black.
        Text::Color tag_color(int64_t argb)
        {
            const auto rgb = static_cast<uint32_t>(argb);
            const int luma = (299 * ((rgb >> 16) & 255) + 587 * ((rgb >> 8) & 255) + 114 * (rgb & 255)) / 1000;
            return luma >= 128 ? Text::WHITE : Text::BLACK;
        }
    }

    PetLook::PetLook(int32_t iid, std::string nm, int32_t uqid,
        Point<int16_t> pos, uint8_t st, int32_t) {

        itemid   = iid;
        name     = nm;
        uniqueid = uqid;
        set_position(pos.x(), pos.y());
        set_stance(st);

        namelabel = { Text::A13M, Text::CENTER, Text::WHITE, Text::NAMETAG, name };

        nl::node src = pet_src(iid);
        for (uint8_t i = 0; i < WARP; ++i) animations[static_cast<Stance>(i)] = src[STANCE_NAMES[i]];
        animations[WARP] = nl::nx::effect["PetEff.img"][std::to_string(iid)]["warp"];
    }

    PetLook::PetLook()
    {
        itemid   = 0;
        name     = "";
        uniqueid = 0;
        stance   = Stance::STAND;
    }

    void PetLook::draw(double viewx, double viewy, float alpha) const
    {
        Point<int16_t> absp = phobj.get_absolute(viewx, viewy, alpha);

        const Animation& shown = acting ? action : animations[stance];
        shown.draw(DrawArgument(absp, flip), alpha);
        draw_frame(acting ? act_accessory : accessory[stance], shown.get_frame_index(), DrawArgument(absp, flip));
        draw_name(absp);
        if (effecting) effect.draw(DrawArgument(absp), alpha);
        balloon.draw(absp - Point<int16_t>(0, 40));
    }

    void PetLook::draw_name(Point<int16_t> position) const
    {
        if (tag.size() < 3)
            return namelabel.draw(position);

        const int16_t width = taglabel.width();
        const Point<int16_t> left = position + Point<int16_t>(-width / 2, 2);
        tag[0].draw(DrawArgument(left));
        tag[1].draw(DrawArgument(left, Point<int16_t>(width, 0)));
        tag[2].draw(DrawArgument(left + Point<int16_t>(width, 0)));
        taglabel.draw(position);
    }

    void PetLook::update(const Physics& physics, Point<int16_t> charpos)
    {
        static const double PETWALKFORCE = 0.35;
        static const double PETFLYFORCE = 0.2;

        Point<int16_t> curpos = phobj.get_position();
        // A sweeping pet walks right up to its loot; a following pet keeps some distance.
        const Point<int16_t> goal = loot_range ? loot_target : charpos;
        const int16_t near = loot_range ? 10 : 50;
        switch (stance)
        {
        case STAND:
        case MOVE:
            if (curpos.distance(charpos) > 150 + loot_range)
            {
                set_position(charpos.x(), charpos.y());
            }
            else
            {
                if (goal.x() - curpos.x() > near)
                {
                    phobj.hforce = PETWALKFORCE;
                    flip = true;
                    set_stance(MOVE);
                }
                else if (goal.x() - curpos.x() < -near)
                {
                    phobj.hforce = -PETWALKFORCE;
                    flip = false;
                    set_stance(MOVE);
                }
                else
                {
                    phobj.hforce = 0.0;
                    set_stance(STAND);
                }
            }
            phobj.type = PhysicsObject::NORMAL;
            phobj.clear_flag(PhysicsObject::NOGRAVITY);
            break;
        case HANG:
            set_position(charpos.x(), charpos.y());
            phobj.set_flag(PhysicsObject::NOGRAVITY);
            break;
        case FLY:
            if ((charpos - curpos).length() > 250)
            {
                set_position(charpos.x(), charpos.y());
            }
            else
            {
                if (charpos.x() - curpos.x() > 50)
                {
                    phobj.hforce = PETFLYFORCE;
                    flip = true;
                }
                else if (charpos.x() - curpos.x() < -50)
                {
                    phobj.hforce = -PETFLYFORCE;
                    flip = false;
                }
                else
                {
                    phobj.hforce = 0.0f;
                }

                if (charpos.y() - curpos.y() > 50.0f)
                {
                    phobj.vforce = PETFLYFORCE;
                }
                else if (charpos.y() - curpos.y() < -50.0f)
                {
                    phobj.vforce = -PETFLYFORCE;
                }
                else
                {
                    phobj.vforce = 0.0f;
                }
            }
            phobj.type = PhysicsObject::FLYING;
            phobj.clear_flag(PhysicsObject::NOGRAVITY);
            break;
        default:
            // TODO: Handle all the other cases
            break;
        }

        physics.move_object(phobj);

        animations[stance].update();
        if (acting && action.update()) acting = false;
        if (effecting && effect.update()) effecting = false;
        balloon.update();
    }

    void PetLook::speak(const std::string& line)
    {
        balloon.change_text(line);
    }

    void PetLook::act(const std::string& name)
    {
        action = pet_src(itemid)[name];
        act_accessory = frames(accessory_src[name]);
        acting = !name.empty();
    }

    void PetLook::set_equipment(int32_t accessory_item, bool label, bool quote)
    {
        if (accessory_item != accessory_id)
        {
            accessory_id = accessory_item;
            accessory_src = accessory_item ?
                nl::nx::character["PetEquip"]["0" + std::to_string(accessory_item) + ".img"][std::to_string(itemid)] : nl::node();
            for (uint8_t i = 0; i < WARP; ++i) accessory[static_cast<Stance>(i)] = frames(accessory_src[STANCE_NAMES[i]]);
            act_accessory.clear();
        }
        const nl::node info = pet_src(itemid)["info"];
        if (label != label_ring)
        {
            label_ring = label;
            tag.clear();
            const nl::node style = nl::nx::ui["NameTag.img"]["pet"][std::to_string(info["nameTag"].get_integer())];
            if (label && info["nameTag"] && style)
            {
                tag = {style["w"], style["c"], style["e"]};
                taglabel = {Text::A13M, Text::CENTER, tag_color(style["clr"].get_integer(-1)), name};
            }
        }
        if (quote != quote_ring)
        {
            quote_ring = quote;
            const nl::node style = nl::nx::ui["ChatBalloon.img"]["pet"][std::to_string(info["chatBalloon"].get_integer())];
            balloon = quote && info["chatBalloon"] && style ? ChatBalloon(style) : ChatBalloon();
        }
    }

    void PetLook::set_loot_target(Point<int16_t> target, int16_t range)
    {
        loot_target = target;
        loot_range = range;
    }

    void PetLook::level_up()
    {
        effect = nl::nx::effect["PetEff.img"]["Basic"]["LevelUp"];
        effecting = true;
    }

    void PetLook::set_position(int16_t x, int16_t y)
    {
        phobj.set_x(x);
        phobj.set_y(y);
    }

    void PetLook::set_stance(Stance st)
    {
        if (stance != st)
        {
            stance = st;
            animations[stance].reset();
        }
    }

    void PetLook::set_stance(uint8_t stancebyte)
    {
        flip = stancebyte % 2 == 1;
        stance = stancebyvalue(stancebyte);
    }

    int32_t PetLook::get_itemid() const
    {
        return itemid;
    }

    PetLook::Stance PetLook::get_stance() const
    {
        return stance;
    }
}
