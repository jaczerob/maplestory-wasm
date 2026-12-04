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

    namespace
    {
        // The secondary stat and its level target; Maplestat::LENGTH when the job has none.
        std::pair<Maplestat::Id, int32_t> secondary(int32_t job, const Base& b)
        {
            const int32_t lv = b.level;
            const bool high_dex = lv < 40 ? b.dex >= 2 * lv + 2 : b.dex >= lv + 42;
            const int32_t dex = high_dex ? (lv < 40 ? lv * 12 / 5 : 96 + (lv - 40) * 6 / 5) : (lv < 40 ? 2 * lv : lv + 40);
            const bool second_branch = job / 10 % 10 == 2 && job < 1000; // Crossbowmen and Gunslingers.
            switch (job / 100 % 10) {
            case 2: return {Maplestat::LUK, lv + 3};
            case 3: return {Maplestat::STR, second_branch ? lv : lv + 5};
            case 4: return {Maplestat::DEX, lv < 40 ? 2 * lv : lv + 40};
            case 5: if (second_branch) return {Maplestat::STR, lv}; [[fallthrough]];
            case 1: return {Maplestat::DEX, dex};
            default: return {Maplestat::LENGTH, 0};
            }
        }
    }

    std::vector<Grant> distribute(int32_t job, const Base& base, int32_t ap)
    {
        const auto primary = primary_stat(job);
        ap = std::min(ap, MAX_GRANT);
        if (primary == Maplestat::LENGTH || ap <= 0) return {};
        const auto [stat, target] = secondary(job, base);
        const int32_t current = stat == Maplestat::STR ? base.str : stat == Maplestat::DEX ? base.dex : base.luk;
        const int32_t raised = std::clamp(target - current, 0, ap);
        std::vector<Grant> grants;
        if (ap > raised) grants.push_back({primary, ap - raised});
        if (raised > 0) grants.push_back({stat, raised});
        return grants;
    }

    // Like a + button, the UI waits for the reply.
    bool auto_assign(int32_t job, const Base& base, int32_t ap)
    {
        const auto grants = distribute(job, base, ap);
        if (grants.empty()) return false;
        UI::get().disable();
        return TypedField::get().auto_assign_ap(grants);
    }

    void cancel_buff(int32_t source) { TypedField::get().cancel_buff(source); }

    void toggle_item_effect(int32_t item_id)
    {
        if (!effect_item(item_id)) return;
        const bool shown = Stage::get().get_player().get_item_effect() == item_id;
        TypedField::get().set_item_effect(shown ? 0 : item_id);
    }
}
