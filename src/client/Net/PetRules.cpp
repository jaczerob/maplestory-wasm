#include "PetRules.h"

#include <algorithm>
#include <cctype>

namespace jrc::pets
{
    namespace
    {
        constexpr size_t ABILITIES = 9;
        // v83 BP_PETABIL_* body parts by ability and pet ordinal (Kitty petAbilitySlots).
        constexpr std::array<std::array<int16_t, MAX_PETS>, ABILITIES> SLOTS{{
            {0, 0, 0}, {22, 33, 41}, {23, 34, 42}, {24, 0, 0}, {25, 0, 0},
            {26, 35, 43}, {27, 36, 44}, {28, 37, 45}, {46, 47, 48}}};
        // v83 pet wear, label ring and quote ring body parts by pet ordinal.
        constexpr std::array<std::array<int16_t, MAX_PETS>, 3> COSMETICS{{{14, 30, 38}, {21, 31, 39}, {29, 32, 40}}};
        constexpr int16_t SWEEP_RANGE = 150;
        constexpr size_t MAX_IGNORED = 255;

        std::string lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        std::string trim(const std::string& text)
        {
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string::npos) return {};
            return text.substr(first, text.find_last_not_of(" \t") - first + 1);
        }
    }

    std::array<int32_t, MAX_PETS>& summoned()
    {
        static std::array<int32_t, MAX_PETS> ids{};
        return ids;
    }

    std::array<int32_t, 2>& potions()
    {
        static std::array<int32_t, 2> ids{};
        return ids;
    }

    bool bind_potion(int32_t key, int32_t type, int32_t action)
    {
        if (key != HP_POTION_KEY && key != MP_POTION_KEY) return false;
        potions()[key - HP_POTION_KEY] = type == POTION_TYPE && potion_slot_item(action) ? action : 0;
        return true;
    }

    int16_t ability_slot(Ability ability, size_t ordinal)
    {
        const auto index = static_cast<size_t>(ability);
        return index < ABILITIES && ordinal < MAX_PETS ? SLOTS[index][ordinal] : 0;
    }

    Ability slot_ability(int16_t body_part, size_t* ordinal)
    {
        for (size_t ability = 1; ability < ABILITIES; ++ability)
            for (size_t pet = 0; pet < MAX_PETS; ++pet)
                if (body_part != 0 && SLOTS[ability][pet] == body_part) {
                    if (ordinal) *ordinal = pet;
                    return static_cast<Ability>(ability);
                }
        return Ability::NONE;
    }

    int16_t cosmetic_slot(int32_t item_id, size_t ordinal)
    {
        const int32_t prefix = item_id / 10000;
        return ordinal < MAX_PETS && (prefix == 180 || prefix == 182 || prefix == 183) ?
            COSMETICS[prefix == 180 ? 0 : prefix - 181][ordinal] : 0;
    }

    int16_t pet_slot(int32_t item_id, Ability ability, size_t ordinal)
    {
        const int16_t slot = ability_slot(ability, ordinal);
        return slot ? slot : cosmetic_slot(item_id, ordinal);
    }

    bool fits(int32_t item_id, Ability ability, int16_t body_part)
    {
        for (size_t pet = 0; pet < MAX_PETS; ++pet)
            if (body_part != 0 && pet_slot(item_id, ability, pet) == body_part) return true;
        return false;
    }

    std::vector<int16_t> slots(size_t ordinal)
    {
        std::vector<int16_t> result;
        if (ordinal < MAX_PETS)
            for (const auto& cosmetic : COSMETICS) result.push_back(cosmetic[ordinal]);
        for (size_t ability = 1; ability < ABILITIES; ++ability)
            if (const int16_t slot = ability_slot(static_cast<Ability>(ability), ordinal)) result.push_back(slot);
        return result;
    }

    std::vector<std::string> words(const std::string& entry)
    {
        std::vector<std::string> result;
        size_t start = 0;
        while (start <= entry.size()) {
            const size_t end = std::min(entry.find('|', start), entry.size());
            if (auto word = lower(trim(entry.substr(start, end - start))); !word.empty()) result.push_back(word);
            start = end + 1;
        }
        return result;
    }

    int32_t match(const std::vector<Command>& commands, const std::string& text, int32_t level)
    {
        const auto said = lower(trim(text));
        if (said.empty()) return -1;
        for (const auto& command : commands)
            if (level >= command.min_level && level <= command.max_level &&
                std::find(command.words.begin(), command.words.end(), said) != command.words.end())
                return command.index;
        return -1;
    }

    bool loots(int32_t item_id, bool pickup_item, bool pickup_meso, const std::vector<int32_t>& ignored)
    {
        if (item_id == 0) return pickup_meso;
        return pickup_item && std::find(ignored.begin(), ignored.end(), item_id) == ignored.end();
    }

    bool claimable(int32_t owner, int32_t party, int32_t me, int32_t my_party, bool lapsed, bool pickup_others)
    {
        const bool ours = (owner == 0 && party == 0) || (me != 0 && owner == me) || (party > 0 && party == my_party);
        return ours || (pickup_others && lapsed);
    }

    int16_t sweep_range(bool sweep_for_drop, bool long_range)
    {
        return sweep_for_drop ? static_cast<int16_t>(long_range ? 2 * SWEEP_RANGE : SWEEP_RANGE) : 0;
    }

    std::vector<int32_t> ignore_list(const std::vector<int32_t>& item_ids)
    {
        std::vector<int32_t> result;
        for (const int32_t id : item_ids)
            if (id > 0 && result.size() < MAX_IGNORED && std::find(result.begin(), result.end(), id) == result.end())
                result.push_back(id);
        return result;
    }

    Pet stats(const kitty_game_v1_InventoryEntry& entry)
    {
        Pet pet{entry.item_id, entry.expiration, entry.pet_id};
        if (!entry.has_pet) return pet;
        const auto& wire = entry.pet;
        pet.name = wire.name ? wire.name : "";
        pet.level = static_cast<int32_t>(wire.level);
        pet.closeness = wire.closeness;
        pet.fullness = static_cast<int32_t>(wire.fullness);
        pet.ignored.assign(wire.ignored_item_ids, wire.ignored_item_ids + wire.ignored_item_ids_count);
        return pet;
    }
}
