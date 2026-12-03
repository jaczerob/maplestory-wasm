#include "InventoryCommands.h"

#include "Mounts.h"
#include "SpecialItems.h"
#include "TypedField.h"

namespace jrc::inventory_commands
{
    using game::TypedField;

    void move(InventoryType::Id tab, int16_t source, int16_t destination) { TypedField::get().move_item(tab, source, tab, destination); }
    void drop(InventoryType::Id tab, int16_t slot, int32_t quantity) { TypedField::get().drop_item(tab, slot, quantity); }

    void equip(int16_t source, Equipslot::Id slot, bool cash)
    {
        TypedField::get().move_item(InventoryType::EQUIP, source, InventoryType::EQUIPPED, static_cast<int16_t>(slot + (cash ? 100 : 0)));
    }

    void unequip(int16_t worn, int16_t destination) { TypedField::get().move_item(InventoryType::EQUIPPED, worn, InventoryType::EQUIP, destination); }
    // Mount food feeds the equipped mount and catch items are thrown at a monster instead of being used.
    void use(int16_t slot, int32_t item_id)
    {
        if (item_id == mounts::FOOD) TypedField::get().feed_mount(slot, item_id);
        else if (special_items::catch_item(item_id)) special_items::throw_item(item_id);
        else TypedField::get().use_item(slot, item_id);
    }
    void scroll(int16_t source, Equipslot::Id slot) { special_items::enhance(source, InventoryType::EQUIPPED, slot); }
    void gather(InventoryType::Id tab) { TypedField::get().arrange(tab, false); }
    void sort(InventoryType::Id tab) { TypedField::get().arrange(tab, true); }
}
