#include "PlayerCombat.h"

#include "../IO/UI.h"
#include "../IO/UITypes/UINotice.h"

#include "TypedField.h"

namespace jrc::player_combat
{
    void touched(const MobAttackResult& result)
    {
        game::TypedField::get().contact(result.oid, result.mobid, result.damage, result.direction == 0);
    }

    static void revive(const Player&) { game::TypedField::get().revive(); }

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
