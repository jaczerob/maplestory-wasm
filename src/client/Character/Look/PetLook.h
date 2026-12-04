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
#include "../../Gameplay/Physics/Physics.h"
#include "../../Graphics/Text.h"
#include "../../IO/Components/ChatBalloon.h"
#include "../../Graphics/Animation.h"
#include "../../Graphics/Texture.h"
#include "../../Template/EnumMap.h"
#include "../../Template/Point.h"

#include <cstdint>
#include <string>
#include <map>

namespace jrc
{
    class PetLook
    {
    public:
        enum Stance : uint8_t
        {
            MOVE,
            STAND,
            JUMP,
            ALERT,
            PRONE,
            FLY,
            HANG,
            WARP,
            LENGTH
        };

        static Stance stancebyvalue(uint8_t value)
        {
            uint8_t valueh = value / 2;
            return valueh >= LENGTH ? STAND : static_cast<Stance>(valueh);
        }

        PetLook(int32_t iid, std::string name, int32_t uniqueid,
            Point<int16_t> pos, uint8_t stance, int32_t fhid);
        PetLook();

        void draw(double viewx, double viewy, float alpha) const;
        void update(const Physics& physics, Point<int16_t> charpos);

        void set_position(int16_t xpos, int16_t ypos);
        void set_stance(Stance stance);
        void set_stance(uint8_t stancebyte);

        int32_t get_itemid() const;
        int32_t get_petid() const { return uniqueid; }
        Stance get_stance() const;
        Point<int16_t> get_position() const { return phobj.get_position(); }
        uint16_t get_foothold() const { return phobj.fhid; }
        // The v83 pet stance byte: twice the stance, plus one when flipped.
        uint8_t get_stancebyte() const { return static_cast<uint8_t>(stance * 2 + (flip ? 1 : 0)); }

        // Shows a chat balloon over the pet.
        void speak(const std::string& line);
        // Plays the pet's named Item.wz animation once, then resumes its stance.
        void act(const std::string& action);
        // Plays the v83 pet level-up effect over the pet.
        void level_up();
        // Wears a v83 pet accessory, drawn only when it has artwork for this pet, and the label and quote rings,
        // which show the pet's own WZ name tag and chat balloon.
        void set_equipment(int32_t accessory, bool label_ring, bool quote_ring);
        // Runs for loot at target while within range of the owner; a range of 0 follows the owner again.
        void set_loot_target(Point<int16_t> target, int16_t range);

    private:
        void draw_name(Point<int16_t> position) const;

        int32_t itemid;
        std::string name;
        int32_t uniqueid;
        Stance stance;
        bool flip;

        EnumMap<Stance, Animation> animations;
        PhysicsObject phobj;
        Text namelabel;
        ChatBalloon balloon;
        Animation action;
        Animation effect;
        bool acting = false;
        bool effecting = false;

        int32_t accessory_id = 0;
        bool label_ring = false;
        bool quote_ring = false;
        nl::node accessory_src;
        EnumMap<Stance, std::vector<Texture>> accessory;
        std::vector<Texture> act_accessory;
        // The label ring's name tag pieces: west, center, east; empty without a ring or a WZ style.
        std::vector<Texture> tag;
        Text taglabel;

        Point<int16_t> loot_target;
        int16_t loot_range = 0;
    };
}
