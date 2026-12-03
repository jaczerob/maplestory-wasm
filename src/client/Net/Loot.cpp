#include "Loot.h"

#include "TypedField.h"

namespace jrc::loot
{
    void pick_up(int32_t oid) { game::TypedField::get().pick_up(oid); }
}
