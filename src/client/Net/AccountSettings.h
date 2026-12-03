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

namespace jrc
{
    // Clears the cached options and requests options and quickslots again, as each field entry does.
    void reload_account_settings();
    void request_extended_quickslots_load();
    void game_settings_loaded(const GameSettings& settings);
    void game_settings_failed();
    // Applies the loaded layout unless the player changed quickslots since the request.
    void quickslots_loaded(const Keyboard::Quickslots& keys);
    void quickslots_failed();
}
