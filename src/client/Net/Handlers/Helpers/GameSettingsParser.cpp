#include "GameSettingsParser.h"

namespace jrc
{
    GameSettings parse_game_settings(InPacket& recv)
    {
        if (recv.length() != 7)
            throw PacketError("Invalid game settings length");
        std::array<uint8_t, 7> values;
        for (size_t i = 0; i < values.size(); ++i)
        {
            values[i] = static_cast<uint8_t>(recv.read_byte());
            const int maximum = i == 2 || i == 3 || i == 6 ? 1 : 100;
            if (values[i] > maximum)
                throw PacketError("Invalid game settings value");
        }
        return {{values[0], values[1], values[4], values[5]}, values[2] != 0, values[3] != 0, values[6] != 0};
    }
}
