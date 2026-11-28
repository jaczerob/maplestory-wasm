#include "Mounts.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../Gameplay/Stage.h"
#endif

namespace jrc::mounts
{
#ifdef KITTY_TYPED_GAME
    bool dismount(int32_t skill_id) { return game::TypedField::get().dismount(skill_id); }
#else
    bool dismount(int32_t) { return false; }
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    // Using the riding skill again ends the ride, as in v83; any other skill is used as usual.
    bool TypedField::dismount(int32_t skill_id)
    {
        if (!skill_id || skill_id != riding_skill_) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_dismount_tag;
        send_mount(cmd);
        return true;
    }

    void TypedField::feed_mount(int16_t slot, int32_t item_id)
    {
        if (slot <= 0 || item_id != mounts::FOOD) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_feed_mount_tag;
        cmd.body.feed_mount = {slot, item_id};
        send_mount(cmd);
    }

    // One mount command at a time; repeated presses while one is pending send nothing.
    void TypedField::send_mount(ClientEnvelope& cmd)
    {
        if (!active_ || mount_) return;
        mount_ = send(cmd);
        feeding_ = cmd.which_body == kitty_game_v1_ClientEnvelope_feed_mount_tag;
    }

    // An accepted change arrives as ActorEffect.mount, an actor update or ActorMountStats; a refusal is shown.
    void TypedField::mount_result(uint64_t request, bool accepted)
    {
        if (!request || request != mount_) return;
        mount_ = 0;
        if (!accepted) messaging::show_status(Text::RED, feeding_ ? mounts::FEED_REFUSED : mounts::DISMOUNT_REFUSED);
    }

    // Shows the actor's mount and morph; a character spawned this frame takes them from its CharSpawn instead.
    void TypedField::mount(int32_t actor_id, const MountLook& ride)
    {
        if (auto character = Stage::get().get_character(actor_id)) character->set_mount(ride);
    }
}
#endif
