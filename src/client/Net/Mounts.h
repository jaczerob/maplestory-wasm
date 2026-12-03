#pragma once
#include "../Character/Mount.h"

#include <cstdint>

#include "field_state.pb.h"

namespace jrc::mounts
{
    // Mount food; the Use path (Net/InventoryCommands.cpp) feeds it to the equipped mount.
    inline constexpr int32_t FOOD = 2260000;
    // Shown when the server refuses a mount command.
    inline constexpr const char* DISMOUNT_REFUSED = "You cannot get off your mount right now.";
    inline constexpr const char* FEED_REFUSED = "You cannot feed your mount right now.";

    // Asks the server to end the ride when skill_id is the owner's riding skill; false otherwise, so the skill
    // is used as usual.
    bool dismount(int32_t skill_id);

    inline MountLook look_of(const kitty_game_v1_ActorMount& mount) { return {mount.mount_id, mount.saddle_id, mount.morph_id}; }
    // A field actor's mount and morph; absent shows neither.
    inline MountLook look_of(const kitty_game_v1_FieldActor& actor) { return actor.has_mount ? look_of(actor.mount) : MountLook{}; }
}
