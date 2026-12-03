#include "AccountSettings.h"

#include "TypedField.h"

#include "../IO/UI.h"
#include "../IO/UITypes/UIGameOptions.h"
#include "../IO/UITypes/UIStatusBar.h"

#include <optional>

namespace jrc::account_settings
{
    void load_options()
    {
        game::TypedField::get().load_settings(kitty_game_v1_SettingsGroup_SETTINGS_GROUP_GAME_OPTIONS);
    }

    void save_options(const GameSettings& settings)
    {
        game::TypedField::get().save_options(settings);
    }

    void load_quickslots()
    {
        game::TypedField::get().load_settings(kitty_game_v1_SettingsGroup_SETTINGS_GROUP_QUICKSLOTS);
    }

    void save_quickslots(const Keyboard::Quickslots& keys)
    {
        game::TypedField::get().save_quickslots(keys);
    }
}

namespace jrc
{
    namespace
    {
        // The load reply has no request ID, so keep the layout revision it answers.
        std::optional<uint64_t> quickslot_load_revision;
    }

    void reload_account_settings()
    {
        GameSettings::ready = false;
        GameSettings::loading = true;
        GameSettings{}.store();
        account_settings::load_options();
        request_extended_quickslots_load();
    }

    void request_extended_quickslots_load()
    {
        quickslot_load_revision = UI::get().get_keyboard().get_quickslots_revision();
        account_settings::load_quickslots();
    }

    void game_settings_loaded(const GameSettings& settings)
    {
        GameSettings::loading = false;
        settings.store();
        GameSettings::ready = true;
        UI::get().apply_audio_settings();
        if (auto options = UI::get().get_element<UIGameOptions>())
            options->received();
    }

    void game_settings_failed()
    {
        GameSettings::loading = false;
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline("Unable to load or save account settings. Reopen Game Options to try again.", UIChatbar::RED);
    }

    void quickslots_loaded(const Keyboard::Quickslots& keys)
    {
        Keyboard& keyboard = UI::get().get_keyboard();
        if (quickslot_load_revision && keyboard.get_quickslots_revision() == *quickslot_load_revision)
            keyboard.set_quickslots_from_server(keys);
    }

    void quickslots_failed()
    {
        if (auto statusbar = UI::get().get_element<UIStatusbar>())
            statusbar->send_chatline("Unable to load or save account quickslots.", UIChatbar::RED);
    }
}
