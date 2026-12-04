#include <doctest/doctest.h>

#include "client/Character/Inventory/EquipQuality.h"
#include "client/Character/Inventory/Inventory.h"
#include "client/Graphics/Texture.h"

#include <limits>

// Quality colors are unrelated to inventory identity and require rendering assets.
namespace jrc { Texture::~Texture() {} }
namespace jrc::EquipQuality
{
    Id check_quality(int32_t, bool, const EnumMap<Equipstat::Id, uint16_t>&) { return WHITE; }
}

namespace
{
    using namespace jrc;
    constexpr int64_t EXPIRES = 133500000000000000LL;

    void add_cash_hat(Inventory& inventory, int16_t slot)
    {
        inventory.add_equip(InventoryType::EQUIP, slot, 1000000, true, EXPIRES, 0, 0, {}, "", 0, 0, 0, 0);
        inventory.set_cash_identity(InventoryType::EQUIP, slot, 123456, EXPIRES);
    }
}

TEST_CASE("Equipping and unequipping cash items preserves identity and expiration")
{
    Inventory inventory;
    inventory.set_slotmax(InventoryType::EQUIP, 2);
    add_cash_hat(inventory, 1);
    REQUIRE(inventory.is_cash(InventoryType::EQUIP, 1));
    REQUIRE(inventory.get_cash_id(InventoryType::EQUIP, 1) == 123456);
    REQUIRE(inventory.get_expiration(InventoryType::EQUIP, 1) == EXPIRES);
    REQUIRE(inventory.find_free_slot(InventoryType::EQUIP) == 2);

    inventory.modify(InventoryType::EQUIP, 1, Inventory::SWAP, -101, Inventory::MOVE_EQUIP);
    CHECK(inventory.get_cash_id(InventoryType::EQUIPPED, 101) == 123456);
    CHECK_FALSE(inventory.get_cash_id(InventoryType::EQUIP, 1));
    inventory.modify(InventoryType::EQUIP, -101, Inventory::SWAP, 2, Inventory::MOVE_UNEQUIP);
    CHECK(inventory.get_cash_id(InventoryType::EQUIP, 2) == 123456);
    CHECK_FALSE(inventory.get_cash_id(InventoryType::EQUIPPED, 101));

    // A full tab has no free slot until an item leaves it.
    add_cash_hat(inventory, 1);
    CHECK(inventory.find_free_slot(InventoryType::EQUIP) == 0);
    inventory.modify(InventoryType::EQUIP, 1, Inventory::REMOVE, 0, Inventory::MOVE_NONE);
    CHECK(inventory.find_free_slot(InventoryType::EQUIP) == 1);
}

TEST_CASE("Pet and consumable records preserve cash IDs and quantities")
{
    Inventory inventory;
    inventory.add_pet(InventoryType::CASH, 1, true, {5000000, EXPIRES, 9, "", 1, 10, 100, {}});
    inventory.set_cash_identity(InventoryType::CASH, 1, 654321, EXPIRES);
    CHECK(inventory.get_cash_id(InventoryType::CASH, 1) == 654321);

    inventory.add_item(InventoryType::USE, 1, 2000000, true, EXPIRES, 30, "", 0);
    inventory.set_cash_identity(InventoryType::USE, 1, 98765, EXPIRES);
    CHECK(inventory.get_item_count(InventoryType::USE, 1) == 30);
    CHECK(inventory.get_cash_id(InventoryType::USE, 1) == 98765);
}

TEST_CASE("Items without a cash identity report none")
{
    Inventory inventory;
    inventory.add_item(InventoryType::USE, 1, 2000000, false, -1, 5, "", 0);
    CHECK_FALSE(inventory.is_cash(InventoryType::USE, 1));
    CHECK(inventory.get_cash_id(InventoryType::USE, 1) == 0);
    CHECK(inventory.get_cash_id(InventoryType::USE, 2) == 0);
    CHECK(inventory.get_item_count(InventoryType::USE, 2) == 0);
}

TEST_CASE("ETC quantities above signed-short range survive updates and totals saturate")
{
    Inventory inventory;
    inventory.add_item(InventoryType::ETC, 1, 4000019, false, -1, 70000, "owner", 8);
    CHECK(inventory.get_item_count(InventoryType::ETC, 1) == 70000);
    inventory.modify(InventoryType::ETC, 1, Inventory::CHANGECOUNT, 80000, Inventory::MOVE_NONE);
    CHECK(inventory.get_item_count(InventoryType::ETC, 1) == 80000);

    inventory.modify(InventoryType::ETC, 1, Inventory::CHANGECOUNT, 1500000000, Inventory::MOVE_NONE);
    inventory.add_item(InventoryType::ETC, 2, 4000019, false, -1, 1500000000, "", 0);
    CHECK(inventory.count_items(4000019) == std::numeric_limits<int32_t>::max());
}
