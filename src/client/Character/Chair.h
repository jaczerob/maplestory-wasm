#pragma once
#include "../Graphics/Animation.h"

#include <vector>

namespace jrc
{
    // A portable chair's art (Item Install/0301.img/<id> effect and effect2), drawn with its seated character.
    class Chair
    {
    public:
        Chair() = default;
        explicit Chair(int32_t item_id);

        int32_t get_item_id() const { return item_id; }
        void update();
        // Draws the layers behind the character, or in front of it (z >= 0), anchored at its feet.
        void draw(bool front, Point<int16_t> feet, bool flip, float alpha) const;

    private:
        struct Layer
        {
            Animation animation;
            Point<int16_t> shift;
            bool front;
        };

        std::vector<Layer> layers;
        int32_t item_id = 0;
    };
}
