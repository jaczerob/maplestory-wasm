#include "PlayerSkills.h"

#include "TypedField.h"

namespace jrc::player_skills
{
    using game::TypedField;

    void use(int32_t skill_id, int32_t) { TypedField::get().use_skill(skill_id); }
    void spend_ap(Maplestat::Id stat) { TypedField::get().spend_ap(stat); }
    void spend_sp(int32_t skill_id) { TypedField::get().spend_sp(skill_id); }
}
