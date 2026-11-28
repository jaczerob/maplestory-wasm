#pragma once
#include "../Configuration.h"
#include "../IO/Keyboard.h"

namespace jrc::account_settings
{
    // Requests the account options; the reply reaches the Game Options window.
    void load_options();
    // Persists options the window already applied locally.
    void save_options(const GameSettings& settings);
    // Requests the account quickslot layout.
    void load_quickslots();
    // Persists a layout the UI already applied locally.
    void save_quickslots(const Keyboard::Quickslots& keys);
}
