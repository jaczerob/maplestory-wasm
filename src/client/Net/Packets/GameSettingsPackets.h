#pragma once

#include "../OutPacket.h"
#include "../../Configuration.h"

namespace jrc
{
    class GameSettingsPacket : public OutPacket
    {
    public:
        GameSettingsPacket() : OutPacket(GAME_SETTINGS) { write_byte(0); }
        explicit GameSettingsPacket(const GameSettings& settings) : OutPacket(GAME_SETTINGS)
        {
            write_byte(1);
            write_byte(settings.percent[GameSettings::BGM]);
            write_byte(settings.percent[GameSettings::SFX]);
            write_byte(settings.bgm_muted);
            write_byte(settings.sfx_muted);
            write_byte(settings.percent[GameSettings::HP]);
            write_byte(settings.percent[GameSettings::MP]);
            write_byte(settings.minimap_simple);
        }
    };
}
