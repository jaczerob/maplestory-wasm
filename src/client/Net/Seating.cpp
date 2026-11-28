#include "Seating.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#endif

namespace jrc::seating
{
#ifdef KITTY_TYPED_GAME
    void sit() { game::TypedField::get().sit(); }
#else
    void sit() {}
#endif
}
