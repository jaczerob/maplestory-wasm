#include "Warp.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/GameplayPackets.h"
#endif

namespace jrc::warp
{
#ifdef KITTY_TYPED_GAME
    bool enter(const std::string& name) { return game::TypedField::get().portal(name); }

    // The server answers with a movement reset; a refused request leaves the player in place.
    bool enter_in_map(const std::string& name)
    {
        game::TypedField::get().portal(name);
        return true;
    }
#else
    bool enter(const std::string& name)
    {
        ChangeMapPacket(false, -1, name, false).dispatch();
        return true;
    }

    bool enter_in_map(const std::string&) { return false; }
#endif
}
