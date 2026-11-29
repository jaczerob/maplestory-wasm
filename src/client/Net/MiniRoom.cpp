#include "MiniRoom.h"

#ifdef KITTY_TYPED_GAME
#include "MiniGame.h"
#include "PlayerShop.h"
#include "TypedField.h"
#include "Handlers/MessagingHandlers.h"
#include "../Gameplay/Stage.h"

namespace jrc::mini_room
{
    bool visit(const MapMiniRooms::Target& target)
    {
        if (target.owner <= 0) return false;
        auto& field = game::TypedField::get();
        if (target.locked && target.kind != MapMiniRooms::HIRED_MERCHANT) {
            if (!field.can_visit()) return false;
            if (MapMiniRooms::game(target.kind)) mini_game::prompt_password(target.owner);
            else player_shop::prompt_password(target.owner);
            return true;
        }
        if (MapMiniRooms::game(target.kind)) return field.visit_mini_game(target.owner);
        return field.visit_shop(target.owner, target.kind == MapMiniRooms::HIRED_MERCHANT);
    }

    std::optional<MapMiniRooms::Room> room(const kitty_game_v1_PlayerShopBalloon& balloon)
    {
        MapMiniRooms::Room room{MapMiniRooms::PLAYER_SHOP, balloon.title ? balloon.title : ""};
        room.seated = balloon.visitors;
        room.locked = balloon.password_protected;
        switch (balloon.kind) {
        case kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_PLAYER_SHOP:
            return room;
        case kitty_game_v1_PlayerShopKind_PLAYER_SHOP_KIND_HIRED_MERCHANT:
            if (!balloon.has_position) return std::nullopt;
            room.kind = MapMiniRooms::HIRED_MERCHANT;
            room.position = Point<int16_t>(balloon.position.x, balloon.position.y);
            room.permit = balloon.permit_item_id;
            room.owner_name = balloon.owner_name ? balloon.owner_name : "";
            return room;
        default:
            return std::nullopt;
        }
    }

    std::optional<MapMiniRooms::Room> room(const kitty_game_v1_MiniGameBalloon& balloon)
    {
        MapMiniRooms::Room room{MapMiniRooms::OMOK, balloon.title ? balloon.title : ""};
        room.locked = balloon.password_protected;
        room.started = balloon.started;
        room.seated = balloon.occupants;
        switch (balloon.kind) {
        case kitty_game_v1_MiniGameKind_MINI_GAME_KIND_OMOK:
            return room;
        case kitty_game_v1_MiniGameKind_MINI_GAME_KIND_MATCH_CARDS:
            room.kind = MapMiniRooms::MATCH_CARDS;
            return room;
        default:
            return std::nullopt;
        }
    }

    std::string refusal_text(kitty_game_v1_PlayerShopCommandStatus status)
    {
        switch (status) {
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ACCEPTED: return {};
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_ROOM_UNAVAILABLE:
            return "That shop is full or has closed.";
        case kitty_game_v1_PlayerShopCommandStatus_PLAYER_SHOP_COMMAND_STATUS_WRONG_PASSWORD:
            return "The password is incorrect.";
        default: return "You cannot visit that shop right now.";
        }
    }

    std::string refusal_text(kitty_game_v1_MiniGameCommandStatus status)
    {
        switch (status) {
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ACCEPTED: return {};
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_ROOM_UNAVAILABLE:
            return "That room is full or has closed.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_WRONG_PASSWORD:
            return "The password is incorrect.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_DEAD:
            return "You cannot join a game while dead.";
        case kitty_game_v1_MiniGameCommandStatus_MINI_GAME_COMMAND_STATUS_NOT_ALLOWED:
            return "You cannot join a game here.";
        default: return "You cannot join that game right now.";
        }
    }
}

namespace jrc::game
{
    // A locked player shop takes its password of up to 20 bytes; an empty one is omitted.
    bool TypedField::visit_shop(int32_t owner_id, bool merchant, const std::string& password)
    {
        if (password.size() > player_shop::MAX_PASSWORD || (merchant && !password.empty())) return false;
        ClientEnvelope cmd{};
        if (merchant) {
            cmd.which_body = kitty_game_v1_ClientEnvelope_merchant_command_tag;
            cmd.body.merchant_command.which_command = kitty_game_v1_MerchantCommand_visit_tag;
            cmd.body.merchant_command.command.visit.owner_id = owner_id;
        } else {
            cmd.which_body = kitty_game_v1_ClientEnvelope_player_shop_command_tag;
            cmd.body.player_shop_command.which_command = kitty_game_v1_PlayerShopCommand_visit_tag;
            cmd.body.player_shop_command.command.visit.owner_id = owner_id;
            if (!password.empty()) cmd.body.player_shop_command.command.visit.password = const_cast<char*>(password.c_str());
        }
        return send_visit(cmd);
    }

    // The wire takes passwords of up to 20 bytes; an empty one is omitted.
    bool TypedField::visit_mini_game(int32_t owner_id, const std::string& password)
    {
        if (password.size() > mini_game::PASSWORD_LIMIT) return false;
        ClientEnvelope cmd{};
        cmd.which_body = kitty_game_v1_ClientEnvelope_mini_game_command_tag;
        cmd.body.mini_game_command.which_command = kitty_game_v1_MiniGameCommand_visit_tag;
        cmd.body.mini_game_command.command.visit.owner_id = owner_id;
        if (!password.empty()) cmd.body.mini_game_command.command.visit.password = const_cast<char*>(password.c_str());
        return send_visit(cmd);
    }

    // Repeated clicks while a visit is pending send nothing.
    bool TypedField::send_visit(ClientEnvelope& cmd)
    {
        if (!active_ || visit_) return false;
        visit_ = send(cmd);
        return visit_ != 0;
    }

    // An accepted visit is presented by the room's own events; a refusal is a red status line.
    void TypedField::visit_result(uint64_t request, const std::string& refusal)
    {
        if (!request || request != visit_) return;
        visit_ = 0;
        if (!refusal.empty()) messaging::show_status(Text::RED, refusal);
    }

    void TypedField::shop_balloon(const kitty_game_v1_PlayerShopBalloonChanged& change)
    {
        auto& rooms = Stage::get().get_minirooms();
        if (const auto shown = change.has_balloon ? mini_room::room(change.balloon) : std::nullopt) rooms.set(change.owner_id, *shown);
        else rooms.remove(change.owner_id, false);
    }

    void TypedField::game_balloon(const kitty_game_v1_MiniGameBalloonChanged& change)
    {
        auto& rooms = Stage::get().get_minirooms();
        if (const auto shown = change.has_balloon ? mini_room::room(change.balloon) : std::nullopt) rooms.set(change.owner_id, *shown);
        else rooms.remove(change.owner_id, true);
    }
}
#endif
