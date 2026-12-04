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
    // The v83 body part a pet accessory (0180xxxx), label ring (0182xxxx) or quote ring (0183xxxx) takes on the pet
    // at ordinal, or 0 for any other item.
    int16_t cosmetic_slot(int32_t item_id, size_t ordinal);
    // The body part a pet item takes on the pet at ordinal: its ability slot, else its cosmetic slot, else 0.
    int16_t pet_slot(int32_t item_id, Ability ability, size_t ordinal);
    // Whether a pet item fits body part on any pet.
    bool fits(int32_t item_id, Ability ability, int16_t body_part);
    // The pet's wear, ring and ability body parts in display order.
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

    // Others may claim a drop once it is this old (v83 ownership).
    constexpr int64_t OWNERSHIP_MS = 15000;
    // Whether a pet loots a drop owned by owner or party (both 0 for anyone's) for the character me in my_party:
    // only its own side's spoils, or with Magic Scales (pickupOthers) also others' once their ownership lapsed.
    bool claimable(int32_t owner, int32_t party, int32_t me, int32_t my_party, bool lapsed, bool pickup_others);

    // How far from its owner a pet with Wing Boots (sweepForDrop) runs for loot; Binoculars (longRange) double it.
    // Kitty distances: no shipped source has the v83 ones. 0 without Wing Boots.
    int16_t sweep_range(bool sweep_for_drop, bool long_range);

    // The v83 key-config pet potion slots after the 90 keys; they hold a USE item (POTION_TYPE) or nothing.
    constexpr int32_t HP_POTION_KEY = 91;
    constexpr int32_t MP_POTION_KEY = 92;
    constexpr int32_t POTION_TYPE = 7;
    // Whether an item may sit in a pet potion slot: a USE item.
    constexpr bool potion_slot_item(int32_t item_id) { return item_id / 1000000 == 2; }
    // The key-config pet potions, HP then MP; 0 when unset. The owner's controls fill them.
    std::array<int32_t, 2>& potions();
    // Applies a key binding to the pet potion slots; false for any other key.
    bool bind_potion(int32_t key, int32_t type, int32_t action);

    // Distinct positive item IDs in order, at most the wire's 255.
    std::vector<int32_t> ignore_list(const std::vector<int32_t>& item_ids);

    // An owner pet item's stats from the wire; a pet item without stats keeps the defaults.
    Pet stats(const kitty_game_v1_InventoryEntry& entry);
}
