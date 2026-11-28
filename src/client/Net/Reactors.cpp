#include "Reactors.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/AttackAndSkillPackets.h"
#endif

namespace jrc::reactors
{
#ifdef KITTY_TYPED_GAME
    void hit(int32_t oid, int16_t, int16_t stance, int32_t skill) { game::TypedField::get().hit_reactor(oid, stance, skill); }
#else
    void hit(int32_t oid, int16_t charx, int16_t stance, int32_t skill) { DamageReactorPacket(oid, charx, stance, skill).dispatch(); }
#endif
}
