#include "Warp.h"

#include "TypedField.h"

namespace jrc::warp
{
    bool enter(const std::string& name) { return game::TypedField::get().portal(name); }

    void complete_intro_scene() { game::TypedField::get().complete_intro_scene(); }
}
