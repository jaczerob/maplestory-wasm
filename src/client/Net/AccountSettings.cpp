#include "AccountSettings.h"

#ifdef KITTY_TYPED_GAME
#include "TypedField.h"
#else
#include "Packets/ExtendedQuickslotPackets.h"
#include "Packets/GameSettingsPackets.h"
#endif

namespace jrc::account_settings
{
    void load_options()
    {
#ifdef KITTY_TYPED_GAME
        game::TypedField::get().load_settings(kitty_game_v1_SettingsGroup_SETTINGS_GROUP_GAME_OPTIONS);
#else
        GameSettingsPacket().dispatch();
#endif
    }

    void save_options(const GameSettings& settings)
    {
#ifdef KITTY_TYPED_GAME
        game::TypedField::get().save_options(settings);
#else
        GameSettingsPacket(settings).dispatch();
#endif
    }

    void load_quickslots()
    {
#ifdef KITTY_TYPED_GAME
        game::TypedField::get().load_settings(kitty_game_v1_SettingsGroup_SETTINGS_GROUP_QUICKSLOTS);
#else
        LoadExtendedQuickslotsPacket().dispatch();
#endif
    }

    void save_quickslots(const Keyboard::Quickslots& keys)
    {
#ifdef KITTY_TYPED_GAME
        game::TypedField::get().save_quickslots(keys);
#else
        SaveExtendedQuickslotsPacket(keys).dispatch();
#endif
    }
}
