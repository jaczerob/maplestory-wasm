#include "Reactors.h"

#include "TypedField.h"

namespace jrc::reactors
{
    void hit(int32_t oid, int16_t stance, int32_t skill) { game::TypedField::get().hit_reactor(oid, stance, skill); }
}
