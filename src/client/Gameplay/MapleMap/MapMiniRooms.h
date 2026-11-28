#pragma once
#include "../../Graphics/Animation.h"
#include "../../IO/Components/MiniRoomBalloon.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

namespace jrc
{
    // Mini-room balloons in the field: shops and games above their owners, hired merchants at a fixed spot with
    // their employee and the owner's name tag below. Each owner holds at most one shop balloon and one game balloon.
    class MapMiniRooms
    {
    public:
        enum Kind : uint8_t { PLAYER_SHOP, HIRED_MERCHANT, OMOK, MATCH_CARDS };

        struct Room
        {
            Kind kind;
            std::string title;
            bool locked = false, started = false;
            uint32_t seated = 0;
            // World position of a hired merchant; other rooms follow their owner.
            std::optional<Point<int16_t>> position;
            // Hired merchants: the permit whose employee is drawn, and the name under it.
            int32_t permit = 0;
            std::string owner_name;
        };

        // A clicked balloon; a locked game asks for its password.
        struct Target
        {
            Kind kind;
            int32_t owner;
            bool locked = false;
        };

        // World position of an owner's feet, or nothing when the owner is not in the field.
        using Locate = std::function<std::optional<Point<int16_t>>(int32_t owner)>;

        // Seats in each kind of room.
        static constexpr uint32_t seats(Kind kind) { return kind == OMOK || kind == MATCH_CARDS ? 2 : 3; }
        static constexpr bool game(Kind kind) { return kind == OMOK || kind == MATCH_CARDS; }
        // The balloon's lower line, such as "Omok 2/2 playing".
        static std::string detail(const Room& room);

        // Shows or replaces the owner's balloon of room's family.
        void set(int32_t owner, Room room);
        // Removes the owner's shop balloon, or its game balloon when game is set.
        void remove(int32_t owner, bool game);
        void clear();

        // Animates the merchants' employees.
        void update();
        // view is the camera offset that turns world positions into screen positions.
        void draw(Point<int16_t> view, const Locate& locate, float alpha = 1.0f) const;
        // The balloon under cursor, a screen position.
        std::optional<Target> find(Point<int16_t> cursor, Point<int16_t> view, const Locate& locate) const;
        const Room* get(int32_t owner, bool game) const;

        // Height of a balloon's bottom above the owner's feet.
        static constexpr int16_t HEAD = 80;

    private:
        struct Shown
        {
            Room room;
            MiniRoomBalloon balloon;
            // Hired merchants only.
            Animation employee;
            Text name;
        };

        // Keyed by (game family, owner).
        std::map<std::pair<bool, int32_t>, Shown> rooms;
    };
}
