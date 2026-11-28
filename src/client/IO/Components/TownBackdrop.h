#pragma once
#include "../../Gameplay/MapleMap/MapBackgrounds.h"
#include "../../Gameplay/MapleMap/MapTilesObjs.h"
#include "../../Graphics/Color.h"
#include "../../Graphics/ScreenTransform.h"
#include "../../Template/Rectangle.h"

#include <array>
#include <cstdint>

namespace jrc
{
    // A town map behind the entry screens: backgrounds, tiles and objects with their animation; no portals or life.
    // One town per visit to character select, never the previous visit's (saved as LastTown).
    class TownBackdrop
    {
    public:
        struct Town
        {
            int32_t mapid;
            // Camera centre x and the flat ground's foothold y, in map coordinates.
            int16_t camera_x;
            int16_t ground_y;
        };

        // Henesys, Lith Harbor, Orbis, Ludibrium and Leafre.
        static constexpr std::array<Town, 5> TOWNS{{
            {100000000, 230, 274}, {104000000, 3539, 527}, {200000000, 945, 143},
            {220000000, -450, 102}, {240000000, 1620, 422}
        }};
        // UI units u (Constants::ui_zoom_for) per map pixel, and the ground line's share of the screen height.
        static constexpr double MAP_UNITS = 0.6;
        static constexpr double GROUND = 0.7;

        // A town index from roll that differs from last; any town when last is out of range.
        static size_t pick(size_t last, size_t roll);
        // Starts a visit: a random town other than the saved one, which it replaces.
        static void new_visit();
        // The current visit's town; starts a visit when none has.
        static size_t visit_town();

        // A town on a screen in UI pixels: the transform from scene to screen, the scene's size in map pixels,
        // the camera offset added to map positions, and the ground's screen y.
        struct Placement
        {
            ScreenTransform transform;
            Point<int16_t> view;
            Point<int16_t> offset;
            float ground;
        };
        static Placement place(const Town& town, const Rectangle<int16_t>& screen);

        explicit TownBackdrop(size_t town = visit_town());

        // Loads the map on the first call, then animates it.
        void update();
        // Fills the whole screen.
        void draw(float alpha) const;
        // The town on the current screen.
        Placement placement() const;

    private:
        void load();

        Town town;
        MapBackgrounds backgrounds;
        MapTilesObjs tilesobjs;
        Color sky;
        bool loaded = false;
    };
}
