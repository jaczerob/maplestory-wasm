#include "Loot.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/GameplayPackets.h"
#endif

namespace jrc::loot
{
#ifdef KITTY_TYPED_GAME
    void pick_up(int32_t oid, Point<int16_t>) { game::TypedField::get().pick_up(oid); }
#else
    void pick_up(int32_t oid, Point<int16_t> position) { PickupItemPacket(oid, position).dispatch(); }
#endif
}
