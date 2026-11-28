#include "MapMiniRooms.h"

#include "nlnx/nx.hpp"

namespace jrc
{
    namespace
    {
        // Screen bottom center of a room's balloon, or nothing while its owner is away.
        std::optional<Point<int16_t>> anchor(int32_t owner, const MapMiniRooms::Room& room, Point<int16_t> view,
            const MapMiniRooms::Locate& locate)
        {
            const auto feet = room.position ? room.position : locate(owner);
            if (!feet) return std::nullopt;
            return *feet + view - Point<int16_t>(0, MapMiniRooms::HEAD);
        }
    }

    std::string MapMiniRooms::detail(const Room& room)
    {
        static constexpr const char* NAMES[] = {"Shop", "Merchant", "Omok", "Match Cards"};
        auto text = std::string(NAMES[room.kind]) + " " + std::to_string(room.seated) + "/" + std::to_string(seats(room.kind));
        return room.started ? text + " playing" : text;
    }

    void MapMiniRooms::set(int32_t owner, Room room)
    {
        const auto key = std::make_pair(game(room.kind), owner);
        MiniRoomBalloon balloon(room.title, detail(room), room.locked);
        Shown shown{std::move(room), std::move(balloon)};
        if (shown.room.kind == HIRED_MERCHANT)
        {
            const auto id = std::to_string(shown.room.permit);
            shown.employee = nl::nx::item["Cash"]["0" + id.substr(0, 3) + ".img"]["0" + id]["employee"]["stand"];
            shown.name = Text(Text::A13M, Text::CENTER, Text::WHITE, Text::NAMETAG, shown.room.owner_name);
        }
        rooms.insert_or_assign(key, std::move(shown));
    }

    void MapMiniRooms::remove(int32_t owner, bool game)
    {
        rooms.erase({game, owner});
    }

    void MapMiniRooms::clear()
    {
        rooms.clear();
    }

    const MapMiniRooms::Room* MapMiniRooms::get(int32_t owner, bool game) const
    {
        const auto found = rooms.find({game, owner});
        return found == rooms.end() ? nullptr : &found->second.room;
    }

    void MapMiniRooms::update()
    {
        for (auto& [key, shown] : rooms)
            if (shown.room.kind == HIRED_MERCHANT) shown.employee.update();
    }

    void MapMiniRooms::draw(Point<int16_t> view, const Locate& locate, float alpha) const
    {
        for (const auto& [key, shown] : rooms)
        {
            if (shown.room.kind == HIRED_MERCHANT && shown.room.position)
            {
                const auto feet = *shown.room.position + view;
                shown.employee.draw(DrawArgument(feet), alpha);
                if (!shown.room.owner_name.empty()) shown.name.draw(feet);
            }
            if (const auto at = anchor(key.second, shown.room, view, locate)) shown.balloon.draw(*at);
        }
    }

    std::optional<MapMiniRooms::Target> MapMiniRooms::find(Point<int16_t> cursor, Point<int16_t> view,
        const Locate& locate) const
    {
        for (const auto& [key, shown] : rooms) {
            const auto at = anchor(key.second, shown.room, view, locate);
            if (at && shown.balloon.bounds(*at).contains(cursor)) return Target{shown.room.kind, key.second, shown.room.locked};
        }
        return std::nullopt;
    }
}
