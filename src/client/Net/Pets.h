#pragma once
#include "PetRules.h"

namespace jrc
{
    class Inventory;
    class Player;
    class MapDrops;
}

namespace jrc::pets
{
    // v83 owner messages when a pet leaves on its own.
    inline constexpr const char* HUNGRY = "Your pet went home hungry. Feed it some Pet Food.";
    inline constexpr const char* EXPIRED = "Your pet's magical time has run out and it has turned back into a doll.";
    // Shown when the server refuses an ignore list.
    inline constexpr const char* IGNORE_REFUSED = "The pet's item ignore list could not be changed.";

    // Summons the pet in a CASH slot, as the lead pet while Shift is held as in v83, or dismisses it when it is out.
    void toggle(int16_t slot, int32_t item_id);
    // Replaces a summoned pet's loot ignore list.
    void set_ignored(int32_t pet_id, const std::vector<int32_t>& item_ids);

    // The pet skill a PetEquip item grants; NONE for every other item.
    Ability ability_of(int32_t item_id);
    // Whether the owner's pet at an active ordinal wears an unexpired item granting ability.
    bool equipped(const Inventory& inventory, size_t ordinal, Ability ability);

    // Runs the owner's pet sweep, auto loot and auto potion once per stage update.
    void update(Player& player, MapDrops& drops);

    // Records whose spoils a field drop is, for the pets' Magic Scales rule; forget drops as they leave.
    void track_drop(const kitty_game_v1_FieldDrop& drop);
    void forget_drop(int32_t oid);
    void forget_drops();
}
