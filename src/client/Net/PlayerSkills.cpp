#include "PlayerSkills.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/AttackAndSkillPackets.h"
#include "Packets/PlayerPackets.h"
#endif

namespace jrc::player_skills
{
#ifdef KITTY_TYPED_GAME
    using game::TypedField;

    void use(int32_t skill_id, int32_t) { TypedField::get().use_skill(skill_id); }
    void spend_ap(Maplestat::Id stat) { TypedField::get().spend_ap(stat); }
    void spend_sp(int32_t skill_id) { TypedField::get().spend_sp(skill_id); }
#else
    void use(int32_t skill_id, int32_t level) { UseSkillPacket(skill_id, level).dispatch(); }
    void spend_ap(Maplestat::Id stat) { SpendApPacket(stat).dispatch(); }
    void spend_sp(int32_t skill_id) { SpendSpPacket(skill_id).dispatch(); }
#endif
}
