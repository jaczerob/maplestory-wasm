#include "KeyBindings.h"

#include "TypedField.h"

namespace jrc::key_bindings
{
    void change(const Updates& updates)
    {
        game::TypedField::get().change_keys(updates);
    }
}
