#pragma once
#include "../Character/Inventory/Pet.h"

#include "field_state.pb.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Asset-free v83 pet rules shared by the pet presenters, the Bag's Pet layer and the auto loot and potion checks.
namespace jrc::pets
{
    // Summoned pets per owner.
    constexpr size_t MAX_PETS = 3;

    // The v83 pet skill a PetEquip item grants (Character.wz PetEquip info flag).
    enum class Ability : uint8_t
    {
        NONE, PICKUP_ITEM, PICKUP_MESO, CONSUME_HP, CONSUME_MP, SWEEP_FOR_DROP, LONG_RANGE, PICKUP_OTHERS, IGNORE_PICKUP
    };

    // The owner's summoned pet IDs by active ordinal, zero when empty; the owner's actor sets them.
    std::array<int32_t, MAX_PETS>& summoned();

    // Pet cash items, 5000000-5009999.
    constexpr bool is_pet(int32_t item_id) { return item_id / 10000 == 500; }

    // The v83 body part (BP_PETABIL_*) holding ability for the pet at active ordinal, or 0 when it has none.
    // Worn cash equipment sits 100 above its body part.
    int16_t ability_slot(Ability ability, size_t ordinal);
    // The ability and pet ordinal a body part holds; NONE for any other part.
    Ability slot_ability(int16_t body_part, size_t* ordinal = nullptr);
    // The pet's ability body parts in display order.
    std::vector<int16_t> slots(size_t ordinal);

    // One WZ pet command: its interact index, chat words and pet level range.
    struct Command
    {
        int32_t index;
        std::vector<std::string> words;
        int32_t min_level, max_level;
    };

    // The words of a PetDialog command entry, split on '|' and lower-cased.
    std::vector<std::string> words(const std::string& entry);
    // The command whose words match the owner's chat line (trimmed, any case) for a pet of level, or -1.
    int32_t match(const std::vector<Command>& commands, const std::string& text, int32_t level);

    // Whether a pet with these pickup skills and ignore list loots the drop; item_id is zero for mesos.
    bool loots(int32_t item_id, bool pickup_item, bool pickup_meso, const std::vector<int32_t>& ignored);

    // Distinct positive item IDs in order, at most the wire's 255.
    std::vector<int32_t> ignore_list(const std::vector<int32_t>& item_ids);

    // An owner pet item's stats from the wire; a pet item without stats keeps the defaults.
    Pet stats(const kitty_game_v1_InventoryEntry& entry);
}
