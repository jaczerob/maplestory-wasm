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
#include "Stage.h"

#include "../Constants.h"

#include "../Audio/Audio.h"
#include "../Graphics/GraphicsGL.h"
#include "../IO/KeyAction.h"
#include "../IO/Messages.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIPlayerMenu.h"
#include "../Configuration.h"
#include "../Net/Pets.h"
#include "../Net/Chat.h"
#include "../Net/Loot.h"
#include "../Net/MiniRoom.h"
#include "../Net/PlayerCombat.h"
#include "../Net/PlayerInfo.h"
#include "../Net/PlayerShop.h"
#include "../Net/Seating.h"
#include "../Net/Warp.h"
#include "../Net/TypedField.h"
#include "MapleMap/MobSkillBook.h"
#include "../Util/Misc.h"

#include "nlnx/nx.hpp"

namespace jrc
{
    Stage::Stage()
        : combat(player, chars, mobs, reactors, physics)
        , pending_intro_warp_mapid(-1)
        , pending_intro_warp_delay_ms(0)
    {
        state = INACTIVE;
        mapid = 0;
    }

    Stage& Stage::get()
    {
        return Singleton<Stage>::get();
    }

    void Stage::init()
    {
        drops.init();
    }

    void Stage::load(int32_t mapid, int8_t portalid)
    {
        switch (state)
        {
        case INACTIVE:
            load_map(mapid);
            respawn(portalid);
            break;
        case TRANSITION:
            respawn(portalid);
            break;
        case ACTIVE:
            break;
        }

        state = ACTIVE;
    }

    void Stage::loadplayer(const CharEntry& entry)
    {
        autobattle.stop(player);
        player = entry;
        playable = player;
    }

    void Stage::clear()
    {
        autobattle.stop(player);
        state = INACTIVE;
        mapid = 0;
        effect = MapEffect();
        weather = MapWeather();
        clock.set(0);
        combo.set(0);
        pending_intro_warp_mapid = -1;
        pending_intro_warp_delay_ms = 0;

        combat.clear();
        chars.clear();
        npcs.clear();
        mobs.clear();
        drops.clear();
        reactors.clear();
        minirooms.clear();
        skillobjects.clear();
    }

    void Stage::load_map(int32_t mapid)
    {
        this->mapid = mapid;

        std::string strid  = string_format::extend_id(mapid, 9);
        std::string prefix = std::to_string(mapid / 100000000);
        nl::node src       = nl::nx::map["Map"]["Map" + prefix][strid + ".img"];

        tilesobjs   = MapTilesObjs(src);
        backgrounds = MapBackgrounds(src["back"]);
        physics     = Physics(src["foothold"]);
        mapinfo     = MapInfo(src, physics.get_fht().get_walls(), physics.get_fht().get_borders());
        portals     = MapPortals(src["portal"], mapid);
        // Keep any effect injected during the fade transition (e.g. intro Scene packets).
        // `clear()` already resets stale effects before starting a map change.
    }

    void Stage::load(int32_t mapid, Point<int16_t> position)
    {
        if (state == INACTIVE)
            load_map(mapid);
        respawn_at(position);
        state = ACTIVE;
    }

    void Stage::respawn(int8_t portalid)
    {
        Point<int16_t> spawnpoint = portals.get_portal_by_id(static_cast<uint8_t>(portalid));
        respawn_at(physics.get_y_below(spawnpoint));
    }

    void Stage::respawn_at(Point<int16_t> startpos)
    {
        Music(mapinfo.get_bgm()).play();

        player.respawn(startpos, mapinfo.is_underwater());
        camera.set_view(mapinfo.get_walls(), mapinfo.get_borders());
        camera.set_position(startpos);
    }

    void Stage::draw(float alpha) const
    {
        if (state != ACTIVE)
        {
            return;
        }

        Point<int16_t> viewpos = camera.position(alpha);
        Point<double> viewrpos = camera.realposition(alpha);
        double viewx = viewrpos.x();
        double viewy = viewrpos.y();

        GraphicsGL::get().drawscreenfill(0.0f, 0.0f, 0.0f, 1.0f);
        backgrounds.drawbackgrounds(viewx, viewy, alpha);
        for (auto id : Layer::IDs)
        {
            tilesobjs.draw(id, viewpos, alpha);
            reactors.draw(id, viewx, viewy, alpha);
            npcs.draw(id, viewx, viewy, alpha);
            mobs.draw(id, viewx, viewy, alpha);
            chars.draw(id, viewx, viewy, alpha);
            player.draw(id, viewx, viewy, alpha);
            drops.draw(id, viewx, viewy, alpha);
        }
        skillobjects.draw(viewx, viewy, alpha);
        minirooms.draw(viewpos, [this](int32_t cid) { return feet_of(cid); }, alpha);
        guide.draw(player.get_phobj().get_absolute(viewx, viewy, alpha), alpha);
        combat.draw(viewx, viewy, alpha);
        portals.draw(viewpos, alpha);
        backgrounds.drawforegrounds(viewx, viewy, alpha);
    }

    void Stage::draw_overlay() const
    {
        if (state != ACTIVE) return;
        weather.draw();
        effect.draw();
        clock.draw();
        combo.draw(clock.active() ? clock.bounds().b() : Constants::usable_ui().t());
    }

    void Stage::update()
    {
        if (state != ACTIVE)
        {
            return;
        }

        combat.update();
        backgrounds.update();
        effect.update();
        weather.update();
        clock.update();
        combo.update();
        guide.update();
        tilesobjs.update();
        minirooms.update();
        skillobjects.update();

        reactors.update(physics);
        npcs.update(physics);
        mobs.update(physics);
        chars.update(physics);
        drops.update(physics);
        if (foreground && !is_intro_input_locked())
            autobattle.update(player, combat, mobs, physics, mapinfo, UI::get().get_keyboard(),
                Setting<PetHPThreshold>::get().load(), Setting<MPThreshold>::get().load());
        else if (autobattle.active())
            autobattle.suspend(player);
        player.update(physics);
        if (is_intro_input_locked())
        {
            // Direction3-style intro scenes present the actor facing left and
            // should not react to local movement intent while the scene runs.
            player.set_direction(false);
        }
        update_intro_warp();
        handle_held_actions();
        update_directional_context();
        check_drops();
        if (accepts_touch_actions()) pets::update(player, drops);

        portals.update(player.get_position());
        camera.update(player.get_position());

        const int32_t touched = mobs.find_colliding(player.get_phobj());
        if (touched)
        {
            game::TypedField::get().body_pressure(touched, mob_skills::now_ms());
        }

        if (player.is_invincible())
        {
            return;
        }

        if (touched)
        {
            if (MobAttack attack = mobs.create_attack(touched))
            {
                player_combat::touched(player.damage(attack));
            }
        }
    }

    void Stage::handle_held_actions()
    {
        if (!playable)
        {
            return;
        }

        // Drive gameplay repeats from the fixed update loop so held jump/attack
        // behave consistently even when platform key-repeat is absent or uneven.
        if (player.is_key_down(KeyAction::JUMP))
        {
            playable->send_action(KeyAction::JUMP, true);
        }

        if (player.is_key_down(KeyAction::ATTACK))
        {
            combat.use_move(0);
        }
        combat.pulse_held();
    }

    void Stage::show_character_effect(int32_t cid, CharEffect::Id effect)
    {
        if (auto character = get_character(cid))
        {
            character->show_effect_id(effect);
        }
    }

    void Stage::check_portals()
    {
        if (player.is_attacking())
        {
            return;
        }

        Point<int16_t> playerpos  = player.get_position();
        Portal::WarpInfo warpinfo = portals.find_warp_at(playerpos);
        if (warpinfo.intramap)
        {
            autobattle.stop(player);
            // A refused request leaves the player in place.
            warp::enter(warpinfo.name);
        }
        else if (warpinfo.valid)
        {
            if (!warp::enter(warpinfo.name))
                return;
            if (warpinfo.has_target_map())
            {
                player.get_stats().set_mapid(warpinfo.mapid);
            }
            Sound(Sound::PORTAL).play();
        }
    }

    void Stage::check_seats()
    {
        if (player.is_sitting() || player.is_attacking())
        {
            return;
        }

        // The server seats the player and answers with a movement reset.
        if (mapinfo.findseat(player.get_position()))
            seating::sit();
    }

    void Stage::check_ladders(bool up)
    {
        if (player.is_climbing() || player.is_attacking())
        {
            return;
        }

        Optional<const Ladder> ladder = mapinfo.findladder(player.get_position(), up);
        player.set_ladder(ladder);
    }

    void Stage::handle_directional_context(KeyAction::Id action, bool down)
    {
        if (!down)
        {
            return;
        }

        switch (action)
        {
        case KeyAction::UP:
            check_ladders(true);
            if (!autobattle.active())
                check_portals();
            break;
        case KeyAction::DOWN:
            check_ladders(false);
            break;
        case KeyAction::LEFT:
        case KeyAction::RIGHT:
            // Re-evaluate ladder attachment using the currently held vertical intent
            // so mixed directional combos behave the same regardless of press order.
            if (player.is_key_down(KeyAction::UP))
            {
                check_ladders(true);
            }
            else if (player.is_key_down(KeyAction::DOWN))
            {
                check_ladders(false);
            }
            break;
        default:
            break;
        }
    }

    void Stage::update_directional_context()
    {
        if (player.is_key_down(KeyAction::UP))
        {
            check_ladders(true);
        }
        else if (player.is_key_down(KeyAction::DOWN))
        {
            check_ladders(false);
        }
    }

    void Stage::check_drops()
    {
        if (!accepts_touch_actions())
        {
            return;
        }

        MapDrops::Loot loot = drops.find_loot_at(player.get_position());
        if (loot.first)
        {
            loot::pick_up(loot.first);
        }
    }

    bool Stage::is_intro_input_locked() const
    {
        return effect.blocks_player_input();
    }

    void Stage::release_intro_locked_actions()
    {
        if (!playable)
        {
            return;
        }

        static constexpr std::array<KeyAction::Id, 7> INTRO_LOCKED_ACTIONS =
        {
            KeyAction::LEFT,
            KeyAction::RIGHT,
            KeyAction::UP,
            KeyAction::DOWN,
            KeyAction::JUMP,
            KeyAction::ATTACK,
            KeyAction::SIT
        };

        for (KeyAction::Id action : INTRO_LOCKED_ACTIONS)
        {
            if (player.is_key_down(action))
            {
                playable->send_action(action, false);
            }
        }
    }

    bool Stage::accepts_touch_actions() const
    {
        return state == ACTIVE && playable && !player.is_dead() && !is_intro_input_locked();
    }

    bool Stage::can_talk_to_nearby_npc() const
    {
        return accepts_touch_actions() && npcs.has_nearby_npc(player.get_position());
    }

    bool Stage::try_talk_to_nearby_npc()
    {
        return accepts_touch_actions() && npcs.interact_nearby(player.get_position());
    }

    void Stage::send_key(KeyType::Id type, int32_t action, bool down)
    {
        if (type == KeyType::ACTION && action == KeyAction::NPCCHAT)
        {
            if (down && state == ACTIVE && playable && !player.is_dead() && !is_intro_input_locked())
                npcs.interact_nearest(player.get_position());
            return;
        }

        if (state != ACTIVE || !playable)
        {
            if (!down && type == KeyType::ACTION && playable)
                playable->send_action(KeyAction::actionbyid(action), false);
            return;
        }

        if (is_intro_input_locked())
        {
            switch (type)
            {
            case KeyType::ACTION:
            case KeyType::SKILL:
            case KeyType::ITEM:
            case KeyType::FACE:
                return;
            default:
                break;
            }
        }

        if (down && AutoBattle::manual_control(type, action))
            autobattle.stop(player);

        switch (type)
        {
        case KeyType::ACTION:
        {
            KeyAction::Id keyaction = KeyAction::actionbyid(action);
            bool repeated_hold = down && player.is_key_down(keyaction);

            handle_directional_context(keyaction, down);
            if (down && !repeated_hold)
            {
                switch (action)
                {
                case KeyAction::SIT:
                    check_seats();
                    break;
                case KeyAction::ATTACK:
                    combat.use_move(0);
                    break;
                default:
                    break;
                }
            }

            if (!repeated_hold || (keyaction != KeyAction::ATTACK && keyaction != KeyAction::JUMP))
            {
                playable->send_action(keyaction, down);
            }
            break;
        }
        case KeyType::SKILL:
            if (down)
                combat.use_move(action);
            else
                combat.release_move(action);
            break;
        case KeyType::ITEM:
            player.use_item(action);
            break;
        case KeyType::FACE:
            player.set_expression(action);
            chat::express(action);
            break;
        default:
            break;
        }
    }

    // NPCs take the cursor first; another character under it opens the player menu.
    Cursor::State Stage::send_cursor(bool pressed, Point<int16_t> position)
    {
        auto world_position = Constants::world_pointer(position.x(), position.y());
        const Point<int16_t> cursor(world_position.first, world_position.second), view = camera.position();
        const auto room = minirooms.find(cursor, view, [this](int32_t cid) { return feet_of(cid); });
        if (room && !is_player(room->owner)) { // The owner is already in its own room.
            if (pressed) mini_room::visit(*room);
            return pressed ? Cursor::IDLE : Cursor::CANCLICK;
        }
        if (room && room->kind == MapMiniRooms::HIRED_MERCHANT) { // The owner re-enters its open merchant.
            if (pressed) player_shop::reenter_merchant();
            return pressed ? Cursor::IDLE : Cursor::CANCLICK;
        }
        if (npcs.send_cursor(false, cursor, view) != Cursor::IDLE)
            return npcs.send_cursor(pressed, cursor, view);
        const int32_t cid = chars.find(cursor, view);
        if (!cid) return Cursor::IDLE;
        if (!pressed) return Cursor::CANCLICK;
        if (auto other = chars.get_char(cid)) UI::get().emplace<UIPlayerMenu>(cid, other->get_name());
        return Cursor::IDLE;
    }

    bool Stage::toggle_autobattle()
    {
        return state == ACTIVE && playable && GameSettings::ready && autobattle.toggle(player);
    }

    void Stage::set_foreground(bool value)
    {
        foreground = value;
        if (!value && autobattle.active())
            autobattle.suspend(player);
    }

    bool Stage::is_player(int32_t cid) const
    {
        return cid == player.get_oid();
    }

    MapNpcs& Stage::get_npcs()
    {
        return npcs;
    }

    MapChars& Stage::get_chars()
    {
        return chars;
    }

    MapMobs& Stage::get_mobs()
    {
        return mobs;
    }

    MapReactors& Stage::get_reactors()
    {
        return reactors;
    }

    MapDrops& Stage::get_drops()
    {
        return drops;
    }

    MapMiniRooms& Stage::get_minirooms()
    {
        return minirooms;
    }

    std::optional<Point<int16_t>> Stage::feet_of(int32_t cid) const
    {
        if (is_player(cid)) return player.get_position();
        const auto other = chars.get_chars()->get(cid);
        if (other && other->is_active()) return other->get_position();
        return std::nullopt;
    }

    Player& Stage::get_player()
    {
        return player;
    }

    int32_t Stage::get_mapid() const
    {
        return mapid;
    }

    Combat& Stage::get_combat()
    {
        return combat;
    }

    Optional<Char> Stage::get_character(int32_t cid)
    {
        if (is_player(cid))
        {
            return player;
        }
        else
        {
            return chars.get_char(cid);
        }
    }

    void Stage::add_effect(const std::string& path)
    {
        effect = MapEffect(path);
        if (is_intro_input_locked())
        {
            player.set_direction(false);
            release_intro_locked_actions();
        }
    }

    void Stage::schedule_intro_warp(int32_t target_mapid, int32_t delay_ms)
    {
        pending_intro_warp_mapid = target_mapid;
        pending_intro_warp_delay_ms = std::max<int32_t>(0, delay_ms);
    }

    void Stage::set_weather(int32_t item_id)
    {
        // The item's info/path names the art, for example "Map/MapHelper.img/weather/snow".
        const std::string prefix = "Map/", path = nl::nx::item["Cash"]["0" + std::to_string(item_id / 10000) + ".img"]
            ["0" + std::to_string(item_id)]["info"]["path"];
        std::vector<Texture> frames;
        if (item_id > 0 && path.compare(0, prefix.size(), prefix) == 0)
            for (nl::node frame : nl::nx::map.resolve(path.substr(prefix.size())))
                if (frame.data_type() == nl::node::type::bitmap) frames.emplace_back(frame);
        weather = MapWeather(frames);
    }

    void Stage::set_event_timer(uint32_t seconds)
    {
        clock.set(seconds);
    }

    void Stage::set_aran_combo(int32_t count)
    {
        combo.set(count);
    }

    void Stage::update_intro_warp()
    {
        if (pending_intro_warp_mapid < 0)
        {
            return;
        }

        pending_intro_warp_delay_ms -= Constants::TIMESTEP;
        if (pending_intro_warp_delay_ms > 0)
        {
            return;
        }

        warp::complete_intro_scene();
        pending_intro_warp_mapid = -1;
        pending_intro_warp_delay_ms = 0;
    }
}
