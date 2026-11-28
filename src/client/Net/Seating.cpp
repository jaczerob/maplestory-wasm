#include "Seating.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../Gameplay/Stage.h"
#endif

namespace jrc::seating
{
#ifdef KITTY_TYPED_GAME
    void sit() { game::TypedField::get().sit(); }
    void chair(int32_t item_id) { game::TypedField::get().sit_chair(item_id); }
    void stand() { game::TypedField::get().stand(); }
#else
    void sit() {}
    void chair(int32_t) {}
    void stand() {}
#endif
}

#ifdef KITTY_TYPED_GAME
namespace jrc::game
{
    void TypedField::sit()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_sit_tag;
        cmd.body.sit.which_seat = kitty_game_v1_Sit_nearest_seat_tag;
        send_seat(cmd);
    }

    void TypedField::sit_chair(int32_t item_id)
    {
        if (!seating::usable_chair(item_id)) return;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_sit_tag;
        cmd.body.sit.which_seat = kitty_game_v1_Sit_chair_item_id_tag;
        cmd.body.sit.seat.chair_item_id = item_id;
        send_seat(cmd);
    }

    void TypedField::stand()
    {
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_stand_tag;
        send_seat(cmd);
    }

    // One seat command at a time; repeated presses while one is pending send nothing.
    void TypedField::send_seat(ClientEnvelope& cmd)
    {
        if (!active_ || seat_) return;
        seat_ = send(cmd);
        standing_ = cmd.which_body == kitty_game_v1_ClientEnvelope_stand_tag;
    }

    // An accepted change already arrived as a MovementReset. A refused Stand means the server holds no seat,
    // which a reset or the owner's own movement has already shown, so only a refused Sit is presented.
    void TypedField::seat_result(uint64_t request, bool accepted)
    {
        if (!request || request != seat_) return;
        seat_ = 0;
        if (!accepted && !standing_) messaging::show_status(Text::RED, seating::REFUSED);
    }

    // Shows the actor's portable chair; a character spawned this frame takes it from its CharSpawn instead.
    void TypedField::seat(const kitty_game_v1_FieldActor& actor)
    {
        if (auto character = Stage::get().get_character(actor.character.character_id))
            character->set_chair(seating::chair_of(actor));
    }
}
#endif
