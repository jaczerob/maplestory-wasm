#pragma once
#include "../Character/Mount.h"

#include <cstdint>

#ifdef KITTY_TYPED_GAME
#include "field_state.pb.h"
#endif

namespace jrc::mounts
{
    // v83 mount food; the typed Use path (Net/InventoryCommands.cpp) feeds it to the equipped mount.
    inline constexpr int32_t FOOD = 2260000;
    // Shown when the server refuses a mount command.
    inline constexpr const char* DISMOUNT_REFUSED = "You cannot get off your mount right now.";
    inline constexpr const char* FEED_REFUSED = "You cannot feed your mount right now.";

    // Asks the typed server to end the ride when skill_id is the owner's riding skill; false otherwise, and always
    // in the v83 build, so the skill is used as usual.
    bool dismount(int32_t skill_id);

#ifdef KITTY_TYPED_GAME
    inline MountLook look_of(const kitty_game_v1_ActorMount& mount) { return {mount.mount_id, mount.saddle_id, mount.morph_id}; }
    // A field actor's mount and morph; absent shows neither.
    inline MountLook look_of(const kitty_game_v1_FieldActor& actor) { return actor.has_mount ? look_of(actor.mount) : MountLook{}; }
#endif
}
