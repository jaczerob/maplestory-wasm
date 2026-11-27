#pragma once
#include "../Template/Rectangle.h"

#include <cmath>

namespace jrc
{
    // Maps draw coordinates onto the screen: screen = draw * scale + offset. Identity by default.
    struct ScreenTransform
    {
        float scale = 1;
        float x = 0;
        float y = 0;

        float apply_x(float value) const { return value * scale + x; }
        float apply_y(float value) const { return value * scale + y; }

        // The draw-space rectangle covering screen, rounded outward.
        Rectangle<int16_t> inverse(const Rectangle<int16_t>& screen) const
        {
            const auto back = [this](float value, float offset, bool up) {
                const float coordinate = (value - offset) / scale;
                return static_cast<int16_t>(up ? std::ceil(coordinate) : std::floor(coordinate));
            };
            return {back(screen.l(), x, false), back(screen.r(), x, true),
                back(screen.t(), y, false), back(screen.b(), y, true)};
        }
    };

    // Sets GraphicsGL's transform for later draws without its OpenGL and FreeType headers; {} restores identity.
    void set_draw_transform(const ScreenTransform& transform = {});
}
