#pragma once
#include "../Gameplay/MapleMap/MapMiniRooms.h"

#ifdef KITTY_TYPED_GAME
#include "field_minigame.pb.h"
#include "field_trade.pb.h"
#endif

#include <optional>
#include <string>

namespace jrc::mini_room
{
#ifdef KITTY_TYPED_GAME
    // Sends VisitPlayerShop, the merchant visit or VisitMiniGame for a clicked balloon, one visit at a time; a locked
    // game first asks for its password. False when nothing was sent or asked.
    bool visit(const MapMiniRooms::Target& target);

    // The field room a wire balloon shows, or nothing for an unknown kind or a merchant without a position.
    std::optional<MapMiniRooms::Room> room(const kitty_game_v1_PlayerShopBalloon& balloon);
    std::optional<MapMiniRooms::Room> room(const kitty_game_v1_MiniGameBalloon& balloon);

    // Shown when the server answers a visit with an error instead of a result.
    inline constexpr const char* REFUSED = "You cannot enter that room right now.";
    // Player-facing text for a refused visit; empty when accepted.
    std::string refusal_text(kitty_game_v1_PlayerShopCommandStatus status);
    std::string refusal_text(kitty_game_v1_MiniGameCommandStatus status);
#else
    // Mini-rooms exist on the typed wire only.
    inline bool visit(const MapMiniRooms::Target&) { return false; }
#endif
}
