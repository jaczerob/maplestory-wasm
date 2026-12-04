#include "TypedField.h"
#include "CombatStatus.h"

#include "../Gameplay/Stage.h"
#include "../IO/UI.h"
#include "../IO/UITypes/UIBuffList.h"

namespace jrc::game
{
    void TypedField::owner_combat(const kitty_game_v1_OwnerSkills& skills)
    {
        auto& stage = Stage::get();
        auto& player = stage.get_player();
        const auto& mobs = stage.get_mobs();
        const int16_t seducer_x = mobs.get_mob_position(seducer_).x();
        player.get_ailments().set(combat_status::owner_ailments(skills, mobs.contains(seducer_) ? &seducer_x : nullptr,
            player.get_position().x(), player.getflip()));
        if (auto bufflist = UI::get().get_element<UIBuffList>(); bufflist && skills.has_battleship_hp)
            bufflist->set_gauge(combat_status::BATTLESHIP, combat_status::battleship_spent(skills.battleship_hp,
                player.get_skilllevel(combat_status::BATTLESHIP), player.get_level()));
    }
}
