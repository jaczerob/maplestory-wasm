#include "FieldActions.h"

#include "TypedField.h"
#include "../Gameplay/Stage.h"
#include "../IO/UI.h"

#include <algorithm>

namespace jrc::field_actions
{
    using game::TypedField;

    kitty_game_v1_AbilityStat ability_stat(Maplestat::Id stat)
    {
        switch (stat) {
        case Maplestat::STR: return kitty_game_v1_AbilityStat_ABILITY_STAT_STRENGTH;
        case Maplestat::DEX: return kitty_game_v1_AbilityStat_ABILITY_STAT_DEXTERITY;
        case Maplestat::INT: return kitty_game_v1_AbilityStat_ABILITY_STAT_INTELLIGENCE;
        case Maplestat::LUK: return kitty_game_v1_AbilityStat_ABILITY_STAT_LUCK;
        case Maplestat::MAXHP: return kitty_game_v1_AbilityStat_ABILITY_STAT_MAX_HP;
        case Maplestat::MAXMP: return kitty_game_v1_AbilityStat_ABILITY_STAT_MAX_MP;
        default: return kitty_game_v1_AbilityStat_ABILITY_STAT_UNSPECIFIED;
        }
    }

    Maplestat::Id primary_stat(int32_t job)
    {
        switch (job / 100 % 10) {
        case 1: return Maplestat::STR;
        case 2: return Maplestat::INT;
        case 3: return Maplestat::DEX;
        case 4: return Maplestat::LUK;
        case 5: return job / 10 % 10 == 2 ? Maplestat::DEX : Maplestat::STR; // Gunslingers use DEX.
        default: return Maplestat::LENGTH;
        }
    }

    // Like a + button, the UI waits for the reply.
    bool auto_assign(int32_t job, int32_t ap)
    {
        const auto stat = primary_stat(job);
        if (stat == Maplestat::LENGTH || ap <= 0) return false;
        UI::get().disable();
        return TypedField::get().auto_assign_ap(stat, std::min(ap, MAX_GRANT));
    }

    void cancel_buff(int32_t source) { TypedField::get().cancel_buff(source); }

    void toggle_item_effect(int32_t item_id)
    {
        if (!effect_item(item_id)) return;
        const bool shown = Stage::get().get_player().get_item_effect() == item_id;
        TypedField::get().set_item_effect(shown ? 0 : item_id);
    }
}
