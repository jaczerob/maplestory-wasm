#include "PlayerCombat.h"

#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/AttackAndSkillPackets.h"
#include "Packets/GameplayPackets.h"
#endif

namespace jrc::player_combat
{
#ifdef KITTY_TYPED_GAME
    void touched(const MobAttackResult& result)
    {
        game::TypedField::get().contact(result.oid, result.mobid, result.damage, result.direction == 0);
    }

    static void revive(const Player&) { game::TypedField::get().revive(); }
#else
    void touched(const MobAttackResult& result) { TakeDamagePacket(result, TakeDamagePacket::TOUCH).dispatch(); }

    // Cosmic enters its death respawn path only when CHANGE_MAP carries a non--1 target map id.
    static void revive(const Player& player) { ChangeMapPacket(true, player.get_stats().get_mapid(), "", false).dispatch(); }
#endif

    void offer_revive(Player& player)
    {
        UI::get().emplace<UIOk>("You have died. Press OK to move to the nearest town.", [&player]() { revive(player); });
    }

    void set_dead(Player& player, bool dead)
    {
        if (dead == player.is_dead())
            return;
        if (dead)
        {
            player.die();
            offer_revive(player);
        }
        else
        {
            player.revive();
            UI::get().remove(UIElement::NOTICE);
        }
    }

    void apply_hp(Player& player) { set_dead(player, player.get_stats().get_stat(Maplestat::HP) == 0); }
}
