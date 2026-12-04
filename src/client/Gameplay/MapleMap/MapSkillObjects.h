#pragma once
#include "MapAreas.h"
#include "MapGrenades.h"
#include "MapSummons.h"

namespace jrc
{
    // Skill objects the server places on the field: summons, ground areas and grenades.
    struct MapSkillObjects
    {
        MapSummons summons;
        MapAreas areas;
        MapGrenades grenades;

        void clear()
        {
            summons.clear();
            areas.clear();
            grenades.clear();
        }

        void update()
        {
            summons.update();
            areas.update();
            grenades.update();
        }

        // Areas lie under summons and grenades.
        void draw(double viewx, double viewy, float alpha) const
        {
            areas.draw(viewx, viewy, alpha);
            summons.draw(viewx, viewy, alpha);
            grenades.draw(viewx, viewy, alpha);
        }
    };
}
