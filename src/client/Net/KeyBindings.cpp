#include "KeyBindings.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/PlayerPackets.h"
#endif

namespace jrc::key_bindings
{
    void change(const Updates& updates)
    {
#ifdef KITTY_TYPED_GAME
        game::TypedField::get().change_keys(updates);
#else
        ChangeKeyMapPacket(updates).dispatch();
#endif
    }
}
