#include <doctest/doctest.h>

#include "client/Character/Inventory/EquipQuality.h"
#include "client/Character/Inventory/Inventory.h"
#include "client/Graphics/Texture.h"
#include "client/Net/PetRules.h"

// Quality colors need rendering assets; pets have none.
namespace jrc { Texture::~Texture() {} }
namespace jrc::EquipQuality
{
    Id check_quality(int32_t, bool, const EnumMap<Equipstat::Id, uint16_t>&) { return WHITE; }
}

using namespace jrc;
using pets::Ability;

TEST_CASE("Pet ability slots follow the v83 body parts for each pet")
{
    CHECK(pets::ability_slot(Ability::PICKUP_ITEM, 0) == 22);
    CHECK(pets::ability_slot(Ability::PICKUP_MESO, 1) == 34);
    CHECK(pets::ability_slot(Ability::PICKUP_OTHERS, 2) == 45);
    CHECK(pets::ability_slot(Ability::IGNORE_PICKUP, 2) == 48);
    CHECK(pets::ability_slot(Ability::CONSUME_HP, 0) == 24);
    // Only the first pet carries the potion pouches.
    CHECK(pets::ability_slot(Ability::CONSUME_HP, 1) == 0);
    CHECK(pets::ability_slot(Ability::CONSUME_MP, 2) == 0);
    CHECK(pets::ability_slot(Ability::NONE, 0) == 0);
    CHECK(pets::ability_slot(Ability::PICKUP_ITEM, 3) == 0);

    size_t ordinal = 9;
    CHECK(pets::slot_ability(42, &ordinal) == Ability::PICKUP_MESO);
    CHECK(ordinal == 2);
    CHECK(pets::slot_ability(47, &ordinal) == Ability::IGNORE_PICKUP);
    CHECK(ordinal == 1);
    for (const int16_t other : {0, 1, 14, 21, 29, 32, 38, 49, 122})
        CHECK(pets::slot_ability(other) == Ability::NONE);

    CHECK(pets::slots(0) == std::vector<int16_t>{14, 21, 29, 22, 23, 24, 25, 26, 27, 28, 46});
    CHECK(pets::slots(1) == std::vector<int16_t>{30, 31, 32, 33, 34, 35, 36, 37, 47});
    CHECK(pets::slots(2) == std::vector<int16_t>{38, 39, 40, 41, 42, 43, 44, 45, 48});
    CHECK(pets::slots(3).empty());
}

TEST_CASE("Pet accessories and rings take the v83 wear, label and quote body parts")
{
    CHECK(pets::cosmetic_slot(1802000, 0) == 14);
    CHECK(pets::cosmetic_slot(1802063, 2) == 38);
    CHECK(pets::cosmetic_slot(1822000, 1) == 31);
    CHECK(pets::cosmetic_slot(1832000, 0) == 29);
    CHECK(pets::cosmetic_slot(1832000, 2) == 40);
    for (const int32_t other : {1812000, 1842000, 1792000, 1002000, 0})
        CHECK(pets::cosmetic_slot(other, 0) == 0);
    CHECK(pets::cosmetic_slot(1802000, 3) == 0);

    // An ability item takes its ability slot; a cosmetic its own; anything else none.
    CHECK(pets::pet_slot(1812000, Ability::PICKUP_MESO, 1) == 34);
    CHECK(pets::pet_slot(1832000, Ability::NONE, 1) == 32);
    CHECK(pets::pet_slot(1002000, Ability::NONE, 0) == 0);

    // Any pet's matching slot fits; another kind's slot does not.
    CHECK(pets::fits(1802000, Ability::NONE, 30));
    CHECK(pets::fits(1822000, Ability::NONE, 39));
    CHECK(pets::fits(1812000, Ability::PICKUP_MESO, 42));
    CHECK_FALSE(pets::fits(1802000, Ability::NONE, 21));
    CHECK_FALSE(pets::fits(1822000, Ability::NONE, 29));
    CHECK_FALSE(pets::fits(1812000, Ability::PICKUP_MESO, 22));
    CHECK_FALSE(pets::fits(1002000, Ability::NONE, 0));
    CHECK_FALSE(pets::fits(1812002, Ability::CONSUME_HP, 35));
}

TEST_CASE("Pets claim their side's spoils, and others' only with Magic Scales once ownership lapses")
{
    // Anyone's drops, the owner's and the party's are always claimable.
    CHECK(pets::claimable(0, 0, 7, 0, false, false));
    CHECK(pets::claimable(7, 0, 7, 0, false, false));
    CHECK(pets::claimable(8, 3, 7, 3, false, false));
    // Another player's drop: never without Magic Scales, and with them only after the window.
    CHECK_FALSE(pets::claimable(8, 0, 7, 0, true, false));
    CHECK_FALSE(pets::claimable(8, 0, 7, 0, false, true));
    CHECK(pets::claimable(8, 0, 7, 0, true, true));
    // Another party, and no party never matches a party drop.
    CHECK_FALSE(pets::claimable(8, 3, 7, 4, false, false));
    CHECK_FALSE(pets::claimable(8, 3, 7, 0, true, false));
    CHECK_FALSE(pets::claimable(0, 3, 0, 0, false, false));
    CHECK(pets::OWNERSHIP_MS == 15000);
}

TEST_CASE("Wing Boots set the sweep range and Binoculars double it")
{
    CHECK(pets::sweep_range(false, false) == 0);
    CHECK(pets::sweep_range(false, true) == 0);
    CHECK(pets::sweep_range(true, false) == 150);
    CHECK(pets::sweep_range(true, true) == 300);
}

TEST_CASE("Key-config pet potion slots keep USE items on keys 91 and 92 only")
{
    pets::potions() = {};
    CHECK(pets::bind_potion(91, 7, 2000000));
    CHECK(pets::bind_potion(92, 7, 2000003));
    CHECK(pets::potions() == std::array<int32_t, 2>{2000000, 2000003});
    // Clearing, another type and a non-USE item empty the slot; other keys are not potion slots.
    CHECK(pets::bind_potion(92, 0, 0));
    CHECK(pets::potions()[1] == 0);
    CHECK(pets::bind_potion(91, 4, 2000000));
    CHECK(pets::potions()[0] == 0);
    CHECK(pets::bind_potion(91, 7, 4000000));
    CHECK(pets::potions()[0] == 0);
    for (const int32_t key : {0, 89, 90, 93})
        CHECK_FALSE(pets::bind_potion(key, 7, 2000000));
    CHECK(pets::potions() == std::array<int32_t, 2>{});
}

TEST_CASE("Pet command words match the owner's chat line within the pet's level range")
{
    CHECK(pets::words("stupid|IHateYou| dummy ") == std::vector<std::string>{"stupid", "ihateyou", "dummy"});
    CHECK(pets::words("sit") == std::vector<std::string>{"sit"});
    CHECK(pets::words("").empty());
    CHECK(pets::words("||").empty());

    const std::vector<pets::Command> commands{
        {0, {"sit"}, 1, 9}, {1, {"sit"}, 10, 19}, {9, {"stupid", "dummy"}, 1, 30}};
    CHECK(pets::match(commands, "sit", 1) == 0);
    CHECK(pets::match(commands, "  SIT ", 9) == 0);
    CHECK(pets::match(commands, "sit", 10) == 1);
    CHECK(pets::match(commands, "dummy", 30) == 9);
    // Other words, partial lines, empty lines and levels outside every range do nothing.
    CHECK(pets::match(commands, "sit down", 1) == -1);
    CHECK(pets::match(commands, "si", 1) == -1);
    CHECK(pets::match(commands, "   ", 1) == -1);
    CHECK(pets::match(commands, "sit", 20) == -1);
    CHECK(pets::match(commands, "sit", 0) == -1);
    CHECK(pets::match({}, "sit", 1) == -1);
}

TEST_CASE("Pets loot only what their pickup equipment and ignore list allow")
{
    const std::vector<int32_t> ignored{4000019};
    CHECK(pets::loots(0, false, true, ignored));
    CHECK_FALSE(pets::loots(0, true, false, ignored));
    CHECK(pets::loots(2000000, true, false, ignored));
    CHECK_FALSE(pets::loots(2000000, false, true, ignored));
    CHECK_FALSE(pets::loots(4000019, true, true, ignored));
    CHECK_FALSE(pets::loots(2000000, false, false, {}));
}

TEST_CASE("Ignore lists keep distinct positive items up to the wire limit")
{
    CHECK(pets::ignore_list({4000019, 0, -5, 2000000, 4000019}) == std::vector<int32_t>{4000019, 2000000});
    CHECK(pets::ignore_list({}).empty());
    std::vector<int32_t> many;
    for (int32_t id = 1; id <= 300; ++id) many.push_back(id);
    const auto kept = pets::ignore_list(many);
    CHECK(kept.size() == 255);
    CHECK(kept.back() == 255);
}

TEST_CASE("Wire pet items keep their stats and ignore list")
{
    int32_t ignored[] = {4000019, 2000000};
    kitty_game_v1_InventoryEntry entry{};
    entry.item_id = 5000000;
    entry.pet_id = 9;
    entry.expiration = 1234;
    const auto bare = pets::stats(entry);
    CHECK(bare.item_id == 5000000);
    CHECK(bare.pet_id == 9);
    CHECK(bare.expiration == 1234);
    CHECK(bare.name.empty());
    CHECK(bare.level == 1);
    CHECK(bare.fullness == 100);
    CHECK(bare.ignored.empty());

    entry.has_pet = true;
    entry.pet.name = const_cast<char*>("Kitty");
    entry.pet.level = 12;
    entry.pet.closeness = 345;
    entry.pet.fullness = 67;
    entry.pet.ignored_item_ids = ignored;
    entry.pet.ignored_item_ids_count = 2;
    const auto full = pets::stats(entry);
    CHECK(full.name == "Kitty");
    CHECK(full.level == 12);
    CHECK(full.closeness == 345);
    CHECK(full.fullness == 67);
    CHECK(full.ignored == std::vector<int32_t>{4000019, 2000000});

    entry.pet.name = nullptr;
    CHECK(pets::stats(entry).name.empty());
}

TEST_CASE("The inventory finds pets by CASH slot and pet ID")
{
    Inventory inventory;
    inventory.add_pet(InventoryType::CASH, 3, true, {5000000, -1, 9, "Kitty", 4, 10, 90, {4000019}});
    inventory.add_item(InventoryType::CASH, 4, 5040000, true, -1, 1, "", 0);
    CHECK(inventory.find_pet(9) == 3);
    CHECK(inventory.find_pet(10) == 0);
    CHECK(inventory.find_pet(0) == 0);
    const auto pet = inventory.get_pet(3);
    REQUIRE(pet);
    CHECK(pet->name == "Kitty");
    CHECK(pet->ignored == std::vector<int32_t>{4000019});
    CHECK_FALSE(inventory.get_pet(4));
    CHECK_FALSE(inventory.get_pet(5));

    inventory.modify(InventoryType::CASH, 3, Inventory::REMOVE, 0, Inventory::MOVE_NONE);
    CHECK(inventory.find_pet(9) == 0);
    CHECK_FALSE(inventory.get_pet(3));
}

TEST_CASE("The owner's summoned pets start empty and keep what the actor sets")
{
    auto& ids = pets::summoned();
    ids = {};
    CHECK(ids == std::array<int32_t, pets::MAX_PETS>{});
    ids = {9, 0, 11};
    CHECK(pets::summoned()[2] == 11);
    ids = {};
}

TEST_CASE("Only pet cash items summon")
{
    CHECK(pets::is_pet(5000000));
    CHECK(pets::is_pet(5009999));
    CHECK_FALSE(pets::is_pet(4999999));
    CHECK_FALSE(pets::is_pet(5010000));
    CHECK_FALSE(pets::is_pet(0));
}
